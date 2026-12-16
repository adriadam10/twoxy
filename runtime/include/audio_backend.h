#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <vector>

#include <SDL3/SDL_audio.h>

class AudioBackend {
public:
    static AudioBackend& Instance();

    bool Init(uint32_t sampleRate, uint32_t channels);
    void Shutdown();

    // Wii AI DMA frames are big-endian and ordered right, left. SDL expects
    // native-endian interleaved left, right samples.
    bool PushWiiAiSamplesBE16(const uint8_t* data, size_t bytes);
    bool PushSamplesLE16(const int16_t* samples, size_t sampleCount);

    // Applied to the final host output, covering both AX and direct AI DMA.
    void SetMasterVolume(float volume);
    void SetMuted(bool muted);
    // Mutes output without touching the user's persisted mute setting.
    void SetSilenced(bool silenced);

private:
    AudioBackend() = default;
    ~AudioBackend() = default;
    AudioBackend(const AudioBackend&) = delete;
    AudioBackend& operator=(const AudioBackend&) = delete;

    bool EnsureInitializedLocked(uint32_t sampleRate, uint32_t channels);
    bool QueueHasCapacityLocked(int incomingBytes);
    uint32_t QueueLimitBytesLocked() const;
    float EffectiveGainLocked() const;
    void ApplyGainLocked();
    // TWOXY_AUDIO_WAV=PATH: everything the game outputs, before a full host queue drops it, as a 16-bit WAV.
    // The header is kept current, since a timed boot is killed rather than shut down.
    void OpenWavLocked();
    void WriteWavLocked(const int16_t* samples, size_t sampleCount);
    void CloseWavLocked();

    mutable std::mutex m_mutex;
    SDL_AudioStream* m_stream = nullptr;
    SDL_AudioSpec m_spec{};
    uint32_t m_sampleRate = 0;
    uint32_t m_channels = 0;
    bool m_initialized = false;
    bool m_audioSubsystemReady = false;
    float m_masterVolume = 1.0f;
    bool m_muted = false;
    bool m_silenced = false;
    bool m_reportedDroppedBlock = false;
    std::vector<int16_t> m_convertBuffer;
    std::FILE* m_wav = nullptr;
    uint32_t m_wavDataBytes = 0;
    uint32_t m_wavBytesSinceHeader = 0;
};
