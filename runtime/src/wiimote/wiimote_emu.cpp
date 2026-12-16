// wiimote_emu.cpp - an emulated Wii Remote with a Nunchuk behind the emulated Bluetooth controller.
//
// What the game sees is a Remote: it reads the EEPROM calibration, finds the Nunchuk on the extension port, sets a
// report mode and gets a data report every 5 ms (200 Hz, Dolphin's UPDATE_FREQ). Ported from Dolphin's WiimoteEmu
// (GPL-2.0-or-later, commit a33da04; see wiimote_emu.h for the files). The IR camera sees the sensor bar only where
// Point() aims (ctl point, TWOXY_POINT), as two dots, without Dolphin's 3D camera model. Not here yet: motion (the
// Remote and the Nunchuk lie still, gravity on +Z), the speaker's sound and rumble.
#include "wiimote_emu.h"

#include "runtime_log.h"
#include "game_clock.h"
#include "wiimote_ext_crypto.h"
#include "wiimote_host.h"

#include <dolphin/pad.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <numeric>
#include <optional>
#include <vector>

namespace WiimoteEmu {
namespace {

using Clock = GameClock::clock;   // a console-time Remote: reports and held presses follow the turbo speed
using Report = std::vector<uint8_t>;

constexpr auto kReportInterval = std::chrono::microseconds(5000);   // 200 Hz
constexpr auto kFrame = std::chrono::microseconds(16667);

// Remote buttons as the core data's two bytes carry them (little-endian u16, WiimoteReport.h ButtonData).
enum : uint16_t {
    kLeft = 0x0001, kRight = 0x0002, kDown = 0x0004, kUp = 0x0008, kPlus = 0x0010,
    kTwo = 0x0100, kOne = 0x0200, kB = 0x0400, kA = 0x0800, kMinus = 0x1000, kHome = 0x8000,
    kButtonMask = 0x9F1F,
};
// Nunchuk buttons, kept apart from the Remote's (Nunchuk.h BUTTON_C/BUTTON_Z, active low on the wire).
enum : uint8_t { kNunchukZ = 0x01, kNunchukC = 0x02 };

// WiimoteEmu.h and Nunchuk.h constants.
constexpr uint8_t kAccelZeroG = 0x80;
constexpr uint8_t kAccelOneG = 0x9A;
constexpr uint16_t kIrLowX = 0x7F, kIrLowY = 0x5D, kIrHighX = 0x380, kIrHighY = 0x2A2;
constexpr uint8_t kStickCenter = 0x80;
constexpr uint8_t kStickGateRadius = 0x60;
constexpr uint8_t kStickRadius = 0x7F;
constexpr size_t kEepromSize = 0x1700;
constexpr uint8_t kEepromI2c = 0x50, kSpeakerI2c = 0x51, kExtensionI2c = 0x52, kCameraI2c = 0x58;
// Extension register file offsets (Extension.h EncryptedExtension::Register).
constexpr uint8_t kRegCalibration = 0x20, kRegKey = 0x40, kRegEncryption = 0xF0, kRegIdentifier = 0xFA;
constexpr uint8_t kEncryptionEnabled = 0xAA;
constexpr std::array<uint8_t, 6> kNunchukId{0x00, 0x00, 0xA4, 0x20, 0x00, 0x00};

enum class Error : uint8_t { Success = 0, Busy = 4, InvalidSpace = 6, Nack = 7, InvalidAddress = 8 };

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

// What the PC asks the Remote to report, sampled at each retrace.
struct Input {
    uint16_t buttons = 0;
    uint8_t nunchukButtons = 0;
    float stickX = 0;   // -1..1
    float stickY = 0;
};

std::mutex g_inputMutex;
Input g_sampled;

// Where the Remote of slot 1 aims, in screen fractions (-1..1, +x right, +y down); off: the camera sees nothing.
struct Pointer {
    bool on = false;
    float x = 0;
    float y = 0;
};
Pointer g_pointer = [] {
    Pointer p;
    if (const char* value = std::getenv("TWOXY_POINT"); value && *value) {
        p.on = std::sscanf(value, "%f,%f", &p.x, &p.y) == 2;
    }
    return p;
}();

// The camera's view of the sensor bar for a pointer: two dots (IRObject, 1024x768), or none. Fitted on SMG2's file
// select cursor (point1, 16/12/2026): the dots at the camera's centre put the cursor at (0, +0.56) of the screen
// (the game expects the bar above the TV); the cursor moves against the dots horizontally and with them
// vertically, 1.5 and 1.05 times as far (point2). The dot gap is a Remote about 2 m from the bar.
struct IrDots {
    bool seen = false;
    uint16_t x[2] = {};
    uint16_t y = 0;
};

IrDots DotsFor(const Pointer& p) {
    constexpr float kSpanX = 233, kSpanY = 248, kCentreY = 245, kGap = 180;
    IrDots d;
    if (!p.on) return d;
    const float cx = 512 - p.x * kSpanX;
    const float cy = kCentreY + p.y * kSpanY;
    d.seen = true;
    d.x[0] = static_cast<uint16_t>(std::clamp(cx - kGap / 2, 0.f, 1023.f));
    d.x[1] = static_cast<uint16_t>(std::clamp(cx + kGap / 2, 0.f, 1023.f));
    d.y = static_cast<uint16_t>(std::clamp(cy, 0.f, 767.f));
    return d;
}

// IR bytes of a data report (Camera.cpp CameraLogic::Update): basic mode (10 bytes, IRBasic pairs) or extended (12
// bytes, IRExtended with a dot size); 0xFF is "no point". Full mode (interleaved 0x3E/0x3F) keeps none.
void WriteIr(uint8_t* out, size_t len, const IrDots& dots) {
    std::fill_n(out, len, 0xFF);
    if (!dots.seen) return;
    if (len == 10) {
        const uint16_t x1 = dots.x[0], x2 = dots.x[1], y = dots.y;
        out[0] = static_cast<uint8_t>(x1);
        out[1] = static_cast<uint8_t>(y);
        out[2] = static_cast<uint8_t>((x2 >> 8) | ((y >> 8) << 2) | ((x1 >> 8) << 4) | ((y >> 8) << 6));
        out[3] = static_cast<uint8_t>(x2);
        out[4] = static_cast<uint8_t>(y);
    } else if (len == 12) {
        constexpr uint8_t kSize = 3;
        for (int i = 0; i < 2; ++i) {
            out[i * 3] = static_cast<uint8_t>(dots.x[i]);
            out[i * 3 + 1] = static_cast<uint8_t>(dots.y);
            out[i * 3 + 2] = static_cast<uint8_t>(kSize | ((dots.x[i] >> 8) << 4) | ((dots.y >> 8) << 6));
        }
    }
}
struct Held {
    uint16_t buttons = 0;
    uint8_t nunchukButtons = 0;
    Clock::time_point until{};
};
std::vector<Held> g_held;

Input CurrentInput() {
    std::lock_guard<std::mutex> lock(g_inputMutex);
    Input input = g_sampled;
    const auto now = Clock::now();
    std::erase_if(g_held, [now](const Held& h) { return h.until <= now; });
    for (const Held& h : g_held) {
        input.buttons |= h.buttons;
        input.nunchukButtons |= h.nunchukButtons;
    }
    return input;
}

class Remote {
public:
    Remote() { Reset(); }

    // A new connection: the Remote as it powers on (WiimoteEmu.cpp Reset), the Nunchuk plugged in.
    void Reset() {
        m_mode = 0x30;
        m_continuous = false;
        m_status = {};
        m_extensionReported = false;
        m_read = {};
        m_replies.clear();
        m_nextReport = Clock::now();
        m_camera.fill(0);
        ResetEeprom();
        ResetNunchuk();
    }

    // Output report from the game, id first (EmuSubroutines.cpp InterruptDataOutput).
    void Output(const uint8_t* report, size_t size) {
        if (size < 2) return;
        const uint8_t id = report[0];
        const uint8_t* p = report + 1;
        const size_t n = size - 1;
        const bool ack = (p[0] & 0x02) != 0;
        switch (id) {
        case 0x10: break;   // rumble: bit 0 of every report, not emulated yet
        case 0x11:
            m_status.leds = p[0] >> 4;
            if (ack) Ack(id, Error::Success);
            break;
        case 0x12:
            if (n >= 2) SetMode(p[1], (p[0] & 0x04) != 0, ack);
            break;
        case 0x13:
            m_status.ir = (p[0] & 0x04) != 0;
            if (ack) Ack(id, Error::Success);
            break;
        case 0x14:
            m_status.speaker = (p[0] & 0x04) != 0;
            if (ack) Ack(id, Error::Success);
            break;
        case 0x15: Status(); break;
        case 0x16:
            if (n >= 21) WriteData(p);
            break;
        case 0x17:
            if (n >= 6) ReadData(p);
            break;
        case 0x18: break;   // speaker data: the sound is not played yet
        case 0x19:
        case 0x1A:
            if (ack) Ack(id, Error::Success);
            break;
        default:
            RT_LOGF(RT_TAG_HLE, "Wii Remote (emulated): unknown output report 0x%02X\n", id);
            break;
        }
    }

    // Next input report: replies first, then a data report every 5 ms (WiimoteEmu.cpp Update).
    bool Next(Report& out) {
        if (!m_replies.empty()) {
            out = std::move(m_replies.front());
            m_replies.pop_front();
            return true;
        }
        const auto now = Clock::now();
        if (now < m_nextReport) return false;
        m_nextReport = std::max(m_nextReport + kReportInterval, now - kReportInterval);
        m_input = CurrentInput();
        // Following an extension port change, reporting stops until the game sets a mode again (WiiBrew).
        if (!m_extensionReported) {
            m_extensionReported = true;
            m_mode = 0;
            Status();
            return Next(out);
        }
        if (ReadChunk()) return Next(out);
        if (m_mode == 0) return false;
        out = DataReport();
        return !out.empty();
    }

    bool WakeRequested() const { return m_input.buttons != 0; }
    void SampleForWake() { m_input = CurrentInput(); }

private:
    struct Flags {
        uint8_t leds = 0;
        bool ir = false;
        bool speaker = false;
    };
    struct ReadRequest {
        uint8_t space = 0;
        uint8_t slave = 0;
        uint16_t address = 0;
        uint16_t size = 0;
    };

    void ResetEeprom() {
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
    void ResetNunchuk() {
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

    uint16_t Buttons() const { return m_input.buttons & kButtonMask; }

    void PushReply(Report report) { m_replies.push_back(std::move(report)); }

    void Ack(uint8_t outputId, Error error) {
        const uint16_t b = Buttons();
        PushReply({0x22, static_cast<uint8_t>(b), static_cast<uint8_t>(b >> 8), outputId, static_cast<uint8_t>(error)});
    }

    // Status report 0x20: buttons, flags (battery low, extension, speaker, IR, LEDs) and the battery (~95 %, as
    // Dolphin's default battery setting).
    void Status() {
        const uint16_t b = Buttons();
        const uint8_t flags = static_cast<uint8_t>((m_extensionReported ? 0x02 : 0) | (m_status.speaker ? 0x04 : 0) |
                                                   (m_status.ir ? 0x08 : 0) | (m_status.leds << 4));
        PushReply({0x20, static_cast<uint8_t>(b), static_cast<uint8_t>(b >> 8), flags, 0, 0, 0x63});
    }

    static bool ValidMode(uint8_t mode) {
        return (mode >= 0x30 && mode <= 0x37) || mode == 0x3D || mode == 0x3E || mode == 0x3F;
    }

    void SetMode(uint8_t mode, bool continuous, bool ack) {
        if (!ValidMode(mode)) return;   // a real Remote ignores the whole report
        m_mode = mode;
        m_continuous = continuous;
        if (ack) Ack(0x12, Error::Success);
    }

    // I2C bus (I2CBus.cpp): the speaker always takes writes, the camera only while enabled, the extension always.
    int BusRead(uint8_t slave, uint8_t address, int count, uint8_t* out) {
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

    int BusWrite(uint8_t slave, uint8_t address, int count, const uint8_t* in) {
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

    void Encrypt(uint8_t* data, uint8_t address, int count) {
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
    void ExtensionData() {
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

    void WriteData(const uint8_t* p) {
        const uint8_t space = (p[0] >> 2) & 3;
        const uint8_t slave = p[1] >> 1;
        const uint16_t address = static_cast<uint16_t>(p[2] << 8 | p[3]);
        const uint8_t size = p[4];
        if (size == 0 || size > 16) return;   // ignored without an ack
        Error error = Error::Success;
        if (space == 0) {
            if (address + size > kEepromSize) error = Error::InvalidAddress;
            else std::copy_n(p + 5, size, m_eeprom.begin() + address);
        } else if (space == 1 || space == 2) {
            if (slave == kEepromI2c) error = Error::InvalidAddress;
            else if (BusWrite(slave, static_cast<uint8_t>(address), size, p + 5) != size) error = Error::Nack;
        } else {
            error = Error::InvalidSpace;
        }
        Ack(0x16, error);
    }

    void ReadData(const uint8_t* p) {
        if (m_read.size != 0) {
            Ack(0x17, Error::Busy);
            return;
        }
        m_read.space = (p[0] >> 2) & 3;
        m_read.slave = p[1] >> 1;
        m_read.address = static_cast<uint16_t>(p[2] << 8 | p[3]);
        m_read.size = static_cast<uint16_t>(p[4] << 8 | p[5]);
        ReadChunk();
    }

    // One read reply of up to 16 bytes (EmuSubroutines.cpp ProcessReadDataRequest).
    bool ReadChunk() {
        const uint16_t count = std::min<uint16_t>(16, m_read.size);
        if (count == 0) return false;
        Report reply(22, 0);
        reply[0] = 0x21;
        const uint16_t b = Buttons();
        reply[1] = static_cast<uint8_t>(b);
        reply[2] = static_cast<uint8_t>(b >> 8);
        reply[4] = static_cast<uint8_t>(m_read.address >> 8);
        reply[5] = static_cast<uint8_t>(m_read.address);
        Error error = Error::Success;
        if (m_read.space == 0) {
            // The whole request out of range is an error, even if its start is readable: games read the
            // calibration only after that error on 0x1770.
            if (m_read.address + m_read.size > kEepromSize) error = Error::InvalidAddress;
            else std::copy_n(m_eeprom.begin() + m_read.address, count, reply.begin() + 6);
        } else if (m_read.space == 1 || m_read.space == 2) {
            if (m_read.slave == kEepromI2c) error = Error::InvalidAddress;
            else if (BusRead(m_read.slave, static_cast<uint8_t>(m_read.address), count, reply.data() + 6) != count)
                error = Error::Nack;
        } else {
            error = Error::InvalidSpace;
        }
        if (error != Error::Success) {
            m_read.size = 0;
            reply[3] = static_cast<uint8_t>(0xF0 | static_cast<uint8_t>(error));
        } else {
            m_read.address = static_cast<uint16_t>(m_read.address + count);
            m_read.size = static_cast<uint16_t>(m_read.size - count);
            reply[3] = static_cast<uint8_t>((count - 1) << 4);
        }
        PushReply(std::move(reply));
        return true;
    }

    // Data report layouts of DataReport.cpp: core at 0, accelerometer at 2, then IR and extension.
    Report DataReport() {
        struct Layout {
            uint8_t size;
            bool core, accel;
            uint8_t irAt, irLen, extAt, extLen;
        };
        Layout l{};
        switch (m_mode) {
        case 0x30: l = {2, true, false, 0, 0, 0, 0}; break;
        case 0x31: l = {5, true, true, 0, 0, 0, 0}; break;
        case 0x32: l = {10, true, false, 0, 0, 2, 8}; break;
        case 0x33: l = {17, true, true, 5, 12, 0, 0}; break;
        case 0x34: l = {21, true, false, 0, 0, 2, 19}; break;
        case 0x35: l = {21, true, true, 0, 0, 5, 16}; break;
        case 0x36: l = {21, true, false, 2, 10, 12, 9}; break;
        case 0x37: l = {21, true, true, 5, 10, 15, 6}; break;
        case 0x3D: l = {21, false, false, 0, 0, 0, 21}; break;
        default: l = {21, true, false, 3, 18, 0, 0}; break;   // interleaved: full IR, no accelerometer yet
        }
        Report r(1 + l.size, 0);
        r[0] = m_mode;
        uint8_t* d = r.data() + 1;
        if (l.core) {
            const uint16_t b = Buttons();
            d[0] = static_cast<uint8_t>(b);
            d[1] = static_cast<uint8_t>(b >> 8);
        }
        if (l.accel) {
            // The Remote at rest, pointing at the screen: gravity on +Z; LSBs in the core bytes' spare bits.
            constexpr uint16_t ax = kAccelZeroG << 2, ay = kAccelZeroG << 2, az = kAccelOneG << 2;
            d[2] = ax >> 2;
            d[3] = ay >> 2;
            d[4] = az >> 2;
            d[0] = static_cast<uint8_t>(d[0] | ((ax & 3) << 5));
            d[1] = static_cast<uint8_t>(d[1] | (((ay >> 1) & 1) << 5) | (((az >> 1) & 1) << 6));
        }
        if (l.irLen) {
            Pointer pointer;
            {
                std::lock_guard<std::mutex> lock(g_inputMutex);
                pointer = g_pointer;
            }
            WriteIr(d + l.irAt, l.irLen, DotsFor(pointer));
        }
        if (l.extLen && BusRead(kExtensionI2c, 0, l.extLen, d + l.extAt) != l.extLen) {
            std::fill_n(d + l.extAt, l.extLen, 0xFF);
        }
        if (m_mode == 0x3E) m_mode = 0x3F;
        else if (m_mode == 0x3F) m_mode = 0x3E;
        return r;
    }

    uint8_t m_mode = 0x30;
    bool m_continuous = false;
    Flags m_status;
    bool m_extensionReported = false;
    ReadRequest m_read;
    std::deque<Report> m_replies;
    Clock::time_point m_nextReport{};
    Input m_input;
    std::array<uint8_t, kEepromSize> m_eeprom{};
    std::array<uint8_t, 0x100> m_ext{};
    std::array<uint8_t, 0x100> m_camera{};
    std::optional<Wiimote::ExtCrypto::Tables> m_crypto;
    bool m_keyDirty = true;
};

// The four slots: a physical Remote where one is attached, else slot 1's emulated Remote. The source is chosen
// while the slot has no link and kept for the whole connection.
class SlotRouter final : public Bluetooth::RemoteHost {
public:
    bool IsAttached(size_t slot) const override {
        const Source s = Choose(slot);
        return s == Source::Real ? Real().IsAttached(slot) : s == Source::Emulated;
    }

    bool ConsumeWake(size_t slot) override {
        switch (Choose(slot)) {
        case Source::Real: return Real().ConsumeWake(slot);
        case Source::Emulated: {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_wake) {
                m_wake = false;
                return true;
            }
            // Asleep after the game ended the connection: any button wakes it, as on a console.
            m_remote.SampleForWake();
            return m_remote.WakeRequested();
        }
        case Source::None: return false;
        }
        return false;
    }

    bool PopInputReport(size_t slot, std::vector<uint8_t>& report) override {
        switch (Choose(slot)) {
        case Source::Real: return Real().PopInputReport(slot, report);
        case Source::Emulated: {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_link != Bluetooth::LinkState::Ready) return false;
            return m_remote.Next(report);
        }
        case Source::None: return false;
        }
        return false;
    }

    void SendOutputReport(size_t slot, const uint8_t* report, size_t size) override {
        switch (Choose(slot)) {
        case Source::Real: Real().SendOutputReport(slot, report, size); break;
        case Source::Emulated: {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_remote.Output(report, size);
            break;
        }
        case Source::None: break;
        }
    }

    void OnLinkStateChanged(size_t slot, Bluetooth::LinkState state) override {
        if (Choose(slot) == Source::Emulated) {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (state != m_link && (state == Bluetooth::LinkState::Ready || state == Bluetooth::LinkState::Down)) {
                m_remote.Reset();
                if (state == Bluetooth::LinkState::Ready) {
                    RT_LOGF(RT_TAG_HLE, "Wii Remote %zu (emulated, with Nunchuk) connected\n", slot + 1);
                }
            }
            m_link = state;
        } else {
            Real().OnLinkStateChanged(slot, state);
        }
        if (state == Bluetooth::LinkState::Down) m_latched[slot] = false;
        else m_latched[slot] = true;
    }

    void OnGuestDisconnect(size_t slot) override {
        if (Choose(slot) == Source::Real) Real().OnGuestDisconnect(slot);
    }

    void OnGuestInquiry(bool active) override { Real().OnGuestInquiry(active); }

    const char* DeviceName(size_t slot) const override {
        return Choose(slot) == Source::Real ? Real().DeviceName(slot) : "Nintendo RVL-CNT-01";
    }

private:
    enum class Source { None, Emulated, Real };

    static Bluetooth::RemoteHost& Real() { return Wiimote::Host(); }

    Source Choose(size_t slot) const {
        if (slot >= m_source.size()) return Source::None;
        if (!m_latched[slot]) {
            m_source[slot] = Real().IsAttached(slot) ? Source::Real : slot == 0 ? Source::Emulated : Source::None;
        }
        return m_source[slot];
    }

    mutable std::array<Source, Bluetooth::kRemoteSlots> m_source{};
    std::array<bool, Bluetooth::kRemoteSlots> m_latched{};
    std::mutex m_mutex;
    Remote m_remote;
    Bluetooth::LinkState m_link = Bluetooth::LinkState::Down;
    bool m_wake = true;
};

struct Name {
    const char* name;
    uint16_t button;
    uint8_t nunchuk;
};
constexpr std::array<Name, 13> kNames = {{
    {"A", kA, 0}, {"B", kB, 0}, {"1", kOne, 0}, {"2", kTwo, 0}, {"PLUS", kPlus, 0}, {"MINUS", kMinus, 0},
    {"HOME", kHome, 0}, {"UP", kUp, 0}, {"DOWN", kDown, 0}, {"LEFT", kLeft, 0}, {"RIGHT", kRight, 0},
    {"C", 0, kNunchukC}, {"Z", 0, kNunchukZ},
}};

} // namespace

// The GameCube pad that Aurora assembles from the keyboard and the first gamepad, as a Remote with a Nunchuk:
// the same button map as Aurora's own WPAD (lib/revolution/wpad/wpad.cpp remote_buttons), the left stick as the
// Nunchuk's. The Dolphin-style mapping of each Remote control comes with step 3 of entrada/remote-emulado.
void SampleInput() {
    static const bool ready = PADInit() != 0;
    if (!ready) return;
    PADStatus pads[PAD_CHANMAX]{};
    PADRead(pads);
    const PADStatus& pad = pads[0];
    Input input;
    if (pad.err == PAD_ERR_NONE) {
        const std::pair<uint32_t, uint16_t> map[] = {
            {PAD_BUTTON_A, kA}, {PAD_BUTTON_B, kB}, {PAD_BUTTON_X, kOne}, {PAD_BUTTON_Y, kTwo},
            {PAD_BUTTON_START, kPlus}, {PAD_BUTTON_UP, kUp}, {PAD_BUTTON_DOWN, kDown},
            {PAD_BUTTON_LEFT, kLeft}, {PAD_BUTTON_RIGHT, kRight},
        };
        for (auto [from, to] : map) {
            if (pad.button & from) input.buttons |= to;
        }
        if (pad.extButton & PAD_BUTTON_BACK) input.buttons |= kMinus;
        if (pad.extButton & PAD_BUTTON_GUIDE) input.buttons |= kHome;
        if (pad.button & PAD_TRIGGER_Z) input.nunchukButtons |= kNunchukZ;
        if (pad.button & PAD_TRIGGER_L) input.nunchukButtons |= kNunchukC;
        input.stickX = pad.stickX / 127.f;
        input.stickY = pad.stickY / 127.f;
    }
    std::lock_guard<std::mutex> lock(g_inputMutex);
    g_sampled = input;
}

void Point(bool on, float x, float y) {
    std::lock_guard<std::mutex> lock(g_inputMutex);
    g_pointer = {on, std::clamp(x, -1.f, 1.f), std::clamp(y, -1.f, 1.f)};
}

bool Press(const std::string& name, uint32_t frames) {
    for (const Name& n : kNames) {
        if (name == n.name) {
            std::lock_guard<std::mutex> lock(g_inputMutex);
            g_held.push_back({n.button, n.nunchuk, Clock::now() + kFrame * std::max<uint32_t>(frames, 1)});
            return true;
        }
    }
    return false;
}

Bluetooth::RemoteHost& Slots() {
    static SlotRouter* router = new SlotRouter();   // never destroyed, as Wiimote::Host's manager
    return *router;
}

} // namespace WiimoteEmu
