// wiimote_emu_memory.cpp - the emulated Remote's memory: the EEPROM with its IR and accelerometer calibration, the
// Nunchuk's register file (identifier, calibration, data, encryption key) and the I2C bus the game reaches them by.
// From Dolphin's WiimoteEmu.cpp, I2CBus.cpp and Extension/Nunchuk.cpp (GPL-2.0-or-later, commit a33da04).
#include "wiimote_emu_remote.h"

#include "runtime_log.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace WiimoteEmu::detail {
namespace {

constexpr uint16_t kIrLowX = 0x7F, kIrLowY = 0x5D, kIrHighX = 0x380, kIrHighY = 0x2A2;
constexpr uint8_t kStickGateRadius = 0x60;
constexpr uint8_t kStickRadius = 0x7F;
// Extension register file offsets (Extension.h EncryptedExtension::Register).
constexpr uint8_t kRegCalibration = 0x20, kRegKey = 0x40, kRegEncryption = 0xF0, kRegIdentifier = 0xFA;
constexpr uint8_t kEncryptionEnabled = 0xAA;
constexpr std::array<uint8_t, 6> kNunchukId{0x00, 0x00, 0xA4, 0x20, 0x00, 0x00};

// Sum of the bytes before the checksum plus 0x55; an extension's second checksum byte adds 0x55 again
// (WiimoteEmu.h UpdateCalibrationDataChecksum).
template <size_t N>
void Checksum(std::array<uint8_t, N>& data, size_t checksumBytes) {
    uint8_t sum = std::accumulate(data.begin(), data.end() - static_cast<long>(checksumBytes), uint8_t{0x55});
    for (size_t i = N - checksumBytes; i < N; ++i) {
        data[i] = sum;
        sum = static_cast<uint8_t>(sum + 0x55);
    }
}

} // namespace

void Remote::ResetEeprom() {
    m_eeprom.fill(0);
    std::array<uint8_t, 11> ir = {
        kIrLowX & 0xFF, kIrLowY & 0xFF,
        static_cast<uint8_t>(((kIrLowY & 0x300) >> 2) | ((kIrLowX & 0x300) >> 4) | ((kIrLowY & 0x300) >> 6) |
                             ((kIrHighX & 0x300) >> 8)),
        kIrHighX & 0xFF, kIrLowY & 0xFF, kIrHighX & 0xFF, kIrHighY & 0xFF,
        static_cast<uint8_t>(((kIrHighY & 0x300) >> 2) | ((kIrHighX & 0x300) >> 4) | ((kIrHighY & 0x300) >> 6) |
                             ((kIrLowX & 0x300) >> 8)),
        kIrLowX & 0xFF, kIrHighY & 0xFF, 0x00,
    };
    Checksum(ir, 1);
    std::array<uint8_t, 10> accel = {kAccelZeroG, kAccelZeroG, kAccelZeroG, 0, kAccelOneG, kAccelOneG, kAccelOneG,
                                     0, 0, 0};
    Checksum(accel, 1);
    std::copy(ir.begin(), ir.end(), m_eeprom.begin() + 0x00);
    std::copy(ir.begin(), ir.end(), m_eeprom.begin() + 0x0B);
    std::copy(accel.begin(), accel.end(), m_eeprom.begin() + 0x16);
    std::copy(accel.begin(), accel.end(), m_eeprom.begin() + 0x20);
    constexpr std::array<uint8_t, 24> unknown16D0 = {0x00, 0x00, 0x00, 0xFF, 0x11, 0xEE, 0x00, 0x00,
                                                     0x33, 0xCC, 0x44, 0xBB, 0x00, 0x00, 0x66, 0x99,
                                                     0x77, 0x88, 0x00, 0x00, 0x2B, 0x01, 0xE8, 0x13};
    std::copy(unknown16D0.begin(), unknown16D0.end(), m_eeprom.begin() + 0x16D0);
}

// Nunchuk.cpp Reset: identifier and calibration (accelerometer at rest, stick gate) with its two checksums.
void Remote::ResetNunchuk() {
    m_ext.fill(0);
    m_crypto.reset();
    m_keyDirty = true;
    std::array<uint8_t, 16> cal = {kAccelZeroG, kAccelZeroG, kAccelZeroG, 0, kAccelOneG, kAccelOneG, kAccelOneG, 0,
                                   kStickCenter + kStickGateRadius, kStickCenter - kStickGateRadius, kStickCenter,
                                   kStickCenter + kStickGateRadius, kStickCenter - kStickGateRadius, kStickCenter,
                                   0, 0};
    Checksum(cal, 2);
    std::copy(cal.begin(), cal.end(), m_ext.begin() + kRegCalibration);
    std::copy(kNunchukId.begin(), kNunchukId.end(), m_ext.begin() + kRegIdentifier);
}

// I2C bus (I2CBus.cpp): the speaker always takes writes, the camera only while enabled, the extension always.
int Remote::BusRead(uint8_t slave, uint8_t address, int count, uint8_t* out) {
    if (slave == kExtensionI2c) {
        ExtensionData();
        for (int i = 0; i < count; ++i) out[i] = m_ext[static_cast<uint8_t>(address + i)];
        if (m_ext[kRegEncryption] == kEncryptionEnabled) Encrypt(out, address, count);
        return count;
    }
    if (slave == kCameraI2c && m_status.ir) {
        for (int i = 0; i < count; ++i) out[i] = m_camera[static_cast<uint8_t>(address + i)];
        return count;
    }
    return 0;
}

int Remote::BusWrite(uint8_t slave, uint8_t address, int count, const uint8_t* in) {
    if (slave == kExtensionI2c) {
        for (int i = 0; i < count; ++i) m_ext[static_cast<uint8_t>(address + i)] = in[i];
        if (address + count > kRegKey && address < kRegKey + 0x10) m_keyDirty = true;
        return count;
    }
    if (slave == kCameraI2c) {
        if (!m_status.ir) return 0;
        for (int i = 0; i < count; ++i) m_camera[static_cast<uint8_t>(address + i)] = in[i];
        return count;
    }
    if (slave == kSpeakerI2c) return count;
    return 0;
}

void Remote::Encrypt(uint8_t* data, uint8_t address, int count) {
    if (m_keyDirty) {
        std::array<uint8_t, 16> key{};
        std::copy_n(m_ext.begin() + kRegKey, key.size(), key.begin());
        m_crypto = Wiimote::ExtCrypto::FromKey(key);
        m_keyDirty = false;
        if (!m_crypto) RT_LOGF(RT_TAG_HLE, "Wii Remote (emulated): extension key not first-party, unencrypted\n");
    }
    if (m_crypto) m_crypto->Encrypt(data, address, static_cast<size_t>(count));
}

// Nunchuk DataFormat at register 0x00: stick, accelerometer (at rest), buttons active low with the accel LSBs.
void Remote::ExtensionData() {
    const auto axis = [](float v) {
        return static_cast<uint8_t>(std::lround(kStickCenter + std::clamp(v, -1.f, 1.f) * kStickRadius));
    };
    constexpr uint16_t ax = kAccelZeroG << 2, ay = kAccelZeroG << 2, az = kAccelOneG << 2;
    m_ext[0] = axis(m_input.stickX);
    m_ext[1] = axis(m_input.stickY);
    m_ext[2] = ax >> 2;
    m_ext[3] = ay >> 2;
    m_ext[4] = az >> 2;
    const uint8_t released = static_cast<uint8_t>(~m_input.nunchukButtons & (kNunchukC | kNunchukZ));
    m_ext[5] = static_cast<uint8_t>(released | ((ax & 3) << 2) | ((ay & 3) << 4) | ((az & 3) << 6));
}

} // namespace WiimoteEmu::detail
