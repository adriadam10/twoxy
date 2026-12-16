// wiimote_emu_reports.cpp - the emulated Remote's HID reports: output reports from the game (LEDs, report mode, IR
// and speaker enables, memory reads and writes) and the input reports back, status, acks, read replies and a data
// report every 5 ms (200 Hz, Dolphin's UPDATE_FREQ). From Dolphin's EmuSubroutines.cpp, WiimoteEmu.cpp and
// DataReport.cpp (GPL-2.0-or-later, commit a33da04).
#include "wiimote_emu_remote.h"

#include "runtime_log.h"

#include <algorithm>
#include <chrono>

namespace WiimoteEmu::detail {
namespace {

constexpr auto kReportInterval = std::chrono::microseconds(5000);   // 200 Hz

bool ValidMode(uint8_t mode) {
    return (mode >= 0x30 && mode <= 0x37) || mode == 0x3D || mode == 0x3E || mode == 0x3F;
}

} // namespace

void Remote::Reset() {
    m_mode = 0x30;
    m_continuous = false;
    m_status = {};
    m_extensionReported = false;
    m_read = {};
    m_replies.clear();
    m_motion = {};
    m_nextReport = Clock::now();
    m_camera.fill(0);
    ResetEeprom();
    ResetNunchuk();
}

void Remote::Output(const uint8_t* report, size_t size) {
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

bool Remote::Next(Report& out) {
    if (!m_replies.empty()) {
        out = std::move(m_replies.front());
        m_replies.pop_front();
        return true;
    }
    const auto now = Clock::now();
    if (now < m_nextReport) return false;
    m_nextReport = std::max(m_nextReport + kReportInterval, now - kReportInterval);
    m_input = CurrentInput();
    m_motion.Step(m_input.shake);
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

void Remote::Ack(uint8_t outputId, Error error) {
    const uint16_t b = Buttons();
    PushReply({0x22, static_cast<uint8_t>(b), static_cast<uint8_t>(b >> 8), outputId, static_cast<uint8_t>(error)});
}

// Status report 0x20: buttons, flags (battery low, extension, speaker, IR, LEDs) and the battery (~95 %, as
// Dolphin's default battery setting).
void Remote::Status() {
    const uint16_t b = Buttons();
    const uint8_t flags = static_cast<uint8_t>((m_extensionReported ? 0x02 : 0) | (m_status.speaker ? 0x04 : 0) |
                                               (m_status.ir ? 0x08 : 0) | (m_status.leds << 4));
    PushReply({0x20, static_cast<uint8_t>(b), static_cast<uint8_t>(b >> 8), flags, 0, 0, 0x63});
}

void Remote::SetMode(uint8_t mode, bool continuous, bool ack) {
    if (!ValidMode(mode)) return;   // a real Remote ignores the whole report
    if (mode != m_mode) {   // rare (a handful per boot): which data, the accelerometer's among them, the game reads
        RT_LOGF(RT_TAG_HLE, "Wii Remote (emulated): data reports 0x%02X\n", mode);
    }
    m_mode = mode;
    m_continuous = continuous;
    if (ack) Ack(0x12, Error::Success);
}

void Remote::WriteData(const uint8_t* p) {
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

void Remote::ReadData(const uint8_t* p) {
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
bool Remote::ReadChunk() {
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
Report Remote::DataReport() {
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
        // Pointing at the screen, gravity on +Z, plus any shake; LSBs in the core bytes' spare bits.
        const auto [ax, ay, az] = m_motion.Accel();
        d[2] = ax >> 2;
        d[3] = ay >> 2;
        d[4] = az >> 2;
        d[0] = static_cast<uint8_t>(d[0] | ((ax & 3) << 5));
        d[1] = static_cast<uint8_t>(d[1] | (((ay >> 1) & 1) << 5) | (((az >> 1) & 1) << 6));
    }
    if (l.irLen) WritePointerIr(d + l.irAt, l.irLen);
    if (l.extLen && BusRead(kExtensionI2c, 0, l.extLen, d + l.extAt) != l.extLen) {
        std::fill_n(d + l.extAt, l.extLen, 0xFF);
    }
    if (m_mode == 0x3E) m_mode = 0x3F;
    else if (m_mode == 0x3F) m_mode = 0x3E;
    return r;
}

} // namespace WiimoteEmu::detail
