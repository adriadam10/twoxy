#include "audio_backend.h"

#include "runtime_log.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include <SDL3/SDL_init.h>

AudioBackend& AudioBackend::Instance() {
    static AudioBackend instance;
    return instance;
}

float AudioBackend::EffectiveGainLocked() const {
    return m_muted || m_silenced ? 0.0f : m_masterVolume;
}

void AudioBackend::ApplyGainLocked() {
    if (m_stream && !SDL_SetAudioStreamGain(m_stream, EffectiveGainLocked())) {
        RT_LOG(RT_TAG_AUDIO) << "SDL_SetAudioStreamGain failed: " << SDL_GetError() << std::endl;
    }
}

void AudioBackend::SetMasterVolume(float volume) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_masterVolume = std::clamp(volume, 0.0f, 1.0f);
    ApplyGainLocked();
}

void AudioBackend::SetMuted(bool muted) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_muted = muted;
    ApplyGainLocked();
}

void AudioBackend::SetSilenced(bool silenced) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_silenced = silenced;
    ApplyGainLocked();
}

bool AudioBackend::EnsureInitializedLocked(uint32_t sampleRate, uint32_t channels) {
    if (m_stream && m_initialized && m_sampleRate == sampleRate && m_channels == channels) {
        return true;
    }

    if (m_stream) {
        SDL_DestroyAudioStream(m_stream);
        m_stream = nullptr;
    }

    m_initialized = false;
    m_sampleRate = 0;
    m_channels = 0;
    m_spec = {};

    if (!m_audioSubsystemReady) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            RT_LOG(RT_TAG_AUDIO) << "SDL_InitSubSystem(SDL_INIT_AUDIO) failed: " << SDL_GetError() << std::endl;
            return false;
        }
        m_audioSubsystemReady = true;
    }

    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_S16LE;
    spec.channels = static_cast<int>(channels);
    spec.freq = static_cast<int>(sampleRate);

    SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream) {
        RT_LOG(RT_TAG_AUDIO) << "SDL_OpenAudioDeviceStream failed: " << SDL_GetError() << std::endl;
        return false;
    }

    if (!SDL_ResumeAudioStreamDevice(stream)) {
        RT_LOG(RT_TAG_AUDIO) << "SDL_ResumeAudioStreamDevice failed: " << SDL_GetError() << std::endl;
        SDL_DestroyAudioStream(stream);
        return false;
    }

    if (!SDL_SetAudioStreamGain(stream, EffectiveGainLocked())) {
        RT_LOG(RT_TAG_AUDIO) << "SDL_SetAudioStreamGain failed: " << SDL_GetError() << std::endl;
        SDL_DestroyAudioStream(stream);
        return false;
    }

    m_stream = stream;
    m_spec = spec;
    m_sampleRate = sampleRate;
    m_channels = channels;
    m_initialized = true;
    OpenWavLocked();
    return true;
}

namespace {

void PutLE32(uint8_t* at, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        at[i] = static_cast<uint8_t>(value >> (8 * i));
    }
}

}  // namespace

void AudioBackend::OpenWavLocked() {
    if (m_wav != nullptr) {
        // One file per run: a later format change is only reported, since the header keeps the first one.
        RT_LOG(RT_TAG_AUDIO) << "TWOXY_AUDIO_WAV: output reopened at " << m_sampleRate << " Hz, " << m_channels
                             << " channels; the file keeps its first format" << std::endl;
        return;
    }
    const char* path = std::getenv("TWOXY_AUDIO_WAV");
    if (path == nullptr || *path == '\0') {
        return;
    }
    m_wav = std::fopen(path, "wb");
    if (m_wav == nullptr) {
        RT_LOG(RT_TAG_AUDIO) << "TWOXY_AUDIO_WAV: cannot open " << path << std::endl;
        return;
    }
    m_wavDataBytes = 0;
    m_wavBytesSinceHeader = 0;
    std::array<uint8_t, 44> header{};
    std::memcpy(header.data(), "RIFF", 4);
    std::memcpy(header.data() + 8, "WAVEfmt ", 8);
    PutLE32(header.data() + 16, 16);
    header[20] = 1;  // PCM
    header[22] = static_cast<uint8_t>(m_channels);
    PutLE32(header.data() + 24, m_sampleRate);
    PutLE32(header.data() + 28, m_sampleRate * m_channels * sizeof(int16_t));
    header[32] = static_cast<uint8_t>(m_channels * sizeof(int16_t));
    header[34] = 16;
    std::memcpy(header.data() + 36, "data", 4);
    PutLE32(header.data() + 4, 36);
    std::fwrite(header.data(), 1, header.size(), m_wav);
    std::fflush(m_wav);
    RT_LOG(RT_TAG_AUDIO) << "TWOXY_AUDIO_WAV: recording " << m_sampleRate << " Hz, " << m_channels
                         << " channels to " << path << std::endl;
}

void AudioBackend::WriteWavLocked(const int16_t* samples, size_t sampleCount) {
    if (m_wav == nullptr) {
        return;
    }
    const auto bytes = static_cast<uint32_t>(sampleCount * sizeof(int16_t));
    std::fwrite(samples, 1, bytes, m_wav);  // little-endian hosts only, like the SDL stream's S16LE
    m_wavDataBytes += bytes;
    m_wavBytesSinceHeader += bytes;
    if (m_wavBytesSinceHeader < m_sampleRate * m_channels * sizeof(int16_t)) {
        return;
    }
    // About once a second: sizes in the header, then flushed, so a killed boot leaves a valid file.
    m_wavBytesSinceHeader = 0;
    std::array<uint8_t, 4> size{};
    PutLE32(size.data(), 36 + m_wavDataBytes);
    std::fseek(m_wav, 4, SEEK_SET);
    std::fwrite(size.data(), 1, 4, m_wav);
    PutLE32(size.data(), m_wavDataBytes);
    std::fseek(m_wav, 40, SEEK_SET);
    std::fwrite(size.data(), 1, 4, m_wav);
    std::fseek(m_wav, 0, SEEK_END);
    std::fflush(m_wav);
}

void AudioBackend::CloseWavLocked() {
    if (m_wav == nullptr) {
        return;
    }
    m_wavBytesSinceHeader = UINT32_MAX / 2;  // forces the header update
    WriteWavLocked(nullptr, 0);
    std::fclose(m_wav);
    m_wav = nullptr;
}

bool AudioBackend::Init(uint32_t sampleRate, uint32_t channels) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return EnsureInitializedLocked(sampleRate, channels);
}

void AudioBackend::Shutdown() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_stream) {
        SDL_DestroyAudioStream(m_stream);
        m_stream = nullptr;
    }
    CloseWavLocked();
    if (m_audioSubsystemReady) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        m_audioSubsystemReady = false;
    }
    m_initialized = false;
    m_sampleRate = 0;
    m_channels = 0;
    m_spec = {};
    m_reportedDroppedBlock = false;
    m_convertBuffer.clear();
}

uint32_t AudioBackend::QueueLimitBytesLocked() const {
    constexpr uint32_t queueMs = 120;

    const uint64_t bytesPerSecond = static_cast<uint64_t>(m_spec.freq) *
                                    static_cast<uint64_t>(m_spec.channels) *
                                    sizeof(int16_t);
    return static_cast<uint32_t>((bytesPerSecond * queueMs) / 1000u);
}

bool AudioBackend::QueueHasCapacityLocked(int incomingBytes) {
    if (!m_stream) {
        return false;
    }
    const int queued = SDL_GetAudioStreamQueued(m_stream);
    if (queued < 0) {
        return true;
    }
    const uint32_t maxQueued = QueueLimitBytesLocked();
    if (static_cast<uint64_t>(queued) + static_cast<uint64_t>(std::max(incomingBytes, 0)) > maxQueued) {
        // Match Dolphin's FIFO overflow behavior: preserve the continuous audio
        // already queued and discard the new block.  Clearing SDL's entire
        // stream creates an audible discontinuity (the severe crackle seen when
        // VI-batched DMA briefly outran playback).
        // A drop is audible; report the first one so it is not invisible.
        if (!m_reportedDroppedBlock) {
            m_reportedDroppedBlock = true;
            RT_LOG(RT_TAG_AUDIO) << "output queue full (" << queued << "/" << maxQueued
                      << " bytes); dropping blocks to preserve continuity" << std::endl;
        }
        return false;
    }
    return true;
}

bool AudioBackend::PushWiiAiSamplesBE16(const uint8_t* data, size_t bytes) {
    if (!data || bytes == 0) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_initialized || !m_stream) {
        return false;
    }

    const size_t sampleCount = bytes / sizeof(int16_t);
    if (sampleCount == 0) {
        return false;
    }

    if (m_convertBuffer.size() < sampleCount) {
        m_convertBuffer.resize(sampleCount);
    }

    const size_t frameCount = sampleCount / 2;
    for (size_t frame = 0; frame < frameCount; ++frame) {
        const size_t rightOffset = frame * 4;
        const size_t leftOffset = rightOffset + 2;
        const uint16_t right = static_cast<uint16_t>(data[rightOffset]) << 8 |
                               static_cast<uint16_t>(data[rightOffset + 1]);
        const uint16_t left = static_cast<uint16_t>(data[leftOffset]) << 8 |
                              static_cast<uint16_t>(data[leftOffset + 1]);
        m_convertBuffer[frame * 2] = static_cast<int16_t>(left);
        m_convertBuffer[frame * 2 + 1] = static_cast<int16_t>(right);
    }

    const int lenBytes = static_cast<int>(frameCount * 2 * sizeof(int16_t));
    WriteWavLocked(m_convertBuffer.data(), frameCount * 2);
    if (!QueueHasCapacityLocked(lenBytes)) {
        return true;
    }
    if (!SDL_PutAudioStreamData(m_stream, m_convertBuffer.data(), lenBytes)) {
        RT_LOG(RT_TAG_AUDIO) << "SDL_PutAudioStreamData failed: " << SDL_GetError() << std::endl;
        return false;
    }

    return true;
}

bool AudioBackend::PushSamplesLE16(const int16_t* samples, size_t sampleCount) {
    if (!samples || sampleCount == 0) {
        return false;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_initialized || !m_stream) {
        return false;
    }

    const int lenBytes = static_cast<int>(sampleCount * sizeof(int16_t));
    WriteWavLocked(samples, sampleCount);
    if (!QueueHasCapacityLocked(lenBytes)) {
        return true;
    }
    if (!SDL_PutAudioStreamData(m_stream, samples, lenBytes)) {
        RT_LOG(RT_TAG_AUDIO) << "SDL_PutAudioStreamData failed: " << SDL_GetError() << std::endl;
        return false;
    }

    return true;
}
