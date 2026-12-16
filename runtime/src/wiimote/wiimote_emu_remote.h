#pragma once

// The emulated Remote's parts, shared by the wiimote_emu*.cpp files (internal: the public side is wiimote_emu.h).
//   wiimote_emu.cpp          the four slots (SlotRouter) and Slots()
//   wiimote_emu_input.cpp    the PC's input as Remote and Nunchuk buttons, held presses (SampleInput, Press)
//   wiimote_emu_bindings.cpp the gamepad through the player's expressions of remote_mapping.h (ReadGamepad)
//   wiimote_emu_motion.cpp   the accelerometer: gravity, and Dolphin's simulated shake (Motion)
//   wiimote_emu_pointer.cpp  where the Remote aims and the IR camera's dots (Point, TWOXY_POINT)
//   wiimote_emu_reports.cpp  output reports from the game and input reports back (status, acks, reads, data)
//   wiimote_emu_memory.cpp   the EEPROM, the Nunchuk's register file and encryption, the I2C bus
// Ported from Dolphin's WiimoteEmu (GPL-2.0-or-later, commit a33da04; see wiimote_emu.h for the files).

#include "game_clock.h"
#include "wiimote_ext_crypto.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace WiimoteEmu::detail {

using Clock = GameClock::clock;   // a console-time Remote: reports and held presses follow the turbo speed
using Report = std::vector<uint8_t>;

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
constexpr uint8_t kStickCenter = 0x80;
constexpr size_t kEepromSize = 0x1700;
constexpr uint8_t kEepromI2c = 0x50, kSpeakerI2c = 0x51, kExtensionI2c = 0x52, kCameraI2c = 0x58;

// What the PC asks the Remote to report, sampled at each retrace.
struct Input {
    uint16_t buttons = 0;
    uint8_t nunchukButtons = 0;
    float stickX = 0;   // -1..1
    float stickY = 0;
    bool shake = false;
};

// The gamepad Aurora gives PAD port 1, through the expressions of remote_mapping.h (wiimote_emu_bindings.cpp): its
// buttons OR'd into input, its stick where it leans further than input's.
void ReadGamepad(Input& input);

// The Remote's movement for its accelerometer (wiimote_emu_motion.cpp), stepped once per data report.
struct Motion {
    using Vec3 = std::array<double, 3>;   // metres, along the Remote's X, Y and Z
    Vec3 position{}, velocity{}, acceleration{};
    void Step(bool shaking);
    std::array<uint16_t, 3> Accel() const;   // 10-bit X, Y, Z counts as the reports carry them
};

// The sampled input with the held presses on top (wiimote_emu_input.cpp).
Input CurrentInput();

// The IR bytes of a data report for where the Remote aims now (wiimote_emu_pointer.cpp): basic mode (10 bytes) or
// extended (12); all 0xFF when it aims away.
void WritePointerIr(uint8_t* out, size_t len);
// Aims the Remote where the mouse is over the game's window, if it moved (wiimote_emu_pointer.cpp).
void SampleMousePointer();
// The gamepad's pointer, relative like Dolphin's Cursor (InputCommon/ControllerEmu/ControlGroup/Cursor.cpp): x, y in
// -1..1 move the pointer at up to STEP_PER_SEC (2 screen halves a second) from where it is; recenter puts it in the
// middle. Nothing while both are still: the mouse keeps the pointer.
void MovePointer(double x, double y, bool recenter);

enum class Error : uint8_t { Success = 0, Busy = 4, InvalidSpace = 6, Nack = 7, InvalidAddress = 8 };

class Remote {
public:
    Remote() { Reset(); }

    // A new connection: the Remote as it powers on (WiimoteEmu.cpp Reset), the Nunchuk plugged in.
    void Reset();
    // Output report from the game, id first (EmuSubroutines.cpp InterruptDataOutput).
    void Output(const uint8_t* report, size_t size);
    // Next input report: replies first, then a data report every 5 ms (WiimoteEmu.cpp Update).
    bool Next(Report& out);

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

    // wiimote_emu_reports.cpp
    uint16_t Buttons() const { return m_input.buttons & kButtonMask; }
    void PushReply(Report report) { m_replies.push_back(std::move(report)); }
    void Ack(uint8_t outputId, Error error);
    void Status();
    void SetMode(uint8_t mode, bool continuous, bool ack);
    void WriteData(const uint8_t* p);
    void ReadData(const uint8_t* p);
    bool ReadChunk();
    Report DataReport();

    // wiimote_emu_memory.cpp
    void ResetEeprom();
    void ResetNunchuk();
    int BusRead(uint8_t slave, uint8_t address, int count, uint8_t* out);
    int BusWrite(uint8_t slave, uint8_t address, int count, const uint8_t* in);
    void Encrypt(uint8_t* data, uint8_t address, int count);
    void ExtensionData();

    uint8_t m_mode = 0x30;
    bool m_continuous = false;
    Flags m_status;
    bool m_extensionReported = false;
    ReadRequest m_read;
    std::deque<Report> m_replies;
    Clock::time_point m_nextReport{};
    Input m_input;
    Motion m_motion;
    std::array<uint8_t, kEepromSize> m_eeprom{};
    std::array<uint8_t, 0x100> m_ext{};
    std::array<uint8_t, 0x100> m_camera{};
    std::optional<Wiimote::ExtCrypto::Tables> m_crypto;
    bool m_keyDirty = true;
};

} // namespace WiimoteEmu::detail
