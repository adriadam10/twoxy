#pragma once

// Emulated Wii Remotes: a Remote with a Nunchuk that the game's own WPAD/KPAD
// drive through the emulated Bluetooth controller, as they drive a physical
// one, but whose HID reports are made here from the PC's input.
//
// The HID side is ported from Dolphin's WiimoteEmu (GPL-2.0-or-later,
// Source/Core/Core/HW/WiimoteEmu: EmuSubroutines.cpp, WiimoteEmu.cpp,
// Extension/Nunchuk.cpp; WiimoteCommon/DataReport.cpp), at commit a33da04:
// output report handling, the EEPROM with its calibration, the I2C bus with the
// extension register file, and the data report layouts.
//
// Slots: a physical Remote on a slot takes it; otherwise slot 1 holds an
// emulated one and the others are empty (dev decision 16/12/2026, as Dolphin's
// per-slot source with slot 1 emulated by default).

#include "bluetooth/bt_controller.h"

#include <cstdint>
#include <string>

namespace WiimoteEmu {

// Reads the PC's input for the emulated Remotes. Called at each VI retrace
// from the guest side (the same context Aurora's PADRead had in Mario Kart Wii).
void SampleInput();

// Holds a Remote or Nunchuk button of slot 1 for `frames` 60 Hz frames, on top
// of the PC's input: the control FIFO's `press` (boot runs without a window).
// Names: A B 1 2 PLUS MINUS HOME UP DOWN LEFT RIGHT C Z, and SHAKE (the spin). False for another name.
bool Press(const std::string& name, uint32_t frames);

// Aims the Remote of slot 1 at a screen point (-1..1, +x right, +y down) or away (on false): the IR camera then sees
// the sensor bar there. TWOXY_POINT=X,Y aims it from the start; the control FIFO's `point`.
void Point(bool on, float x, float y);

// The Bluetooth controller's view of the four slots: physical Remotes from
// Wiimote::Host's manager, emulated ones from here.
Bluetooth::RemoteHost& Slots();

} // namespace WiimoteEmu
