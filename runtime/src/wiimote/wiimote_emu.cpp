// wiimote_emu.cpp - an emulated Wii Remote with a Nunchuk behind the emulated Bluetooth controller.
//
// What the game sees is a Remote: it reads the EEPROM calibration, finds the Nunchuk on the extension port, sets a
// report mode and gets a data report every 5 ms (200 Hz, Dolphin's UPDATE_FREQ). Ported from Dolphin's WiimoteEmu
// (GPL-2.0-or-later, commit a33da04; see wiimote_emu.h for the files). The IR camera sees the sensor bar only where
// Point() aims (ctl point, TWOXY_POINT), as two dots, without Dolphin's 3D camera model. Not here yet: motion (the
// Remote and the Nunchuk lie still, gravity on +Z), the speaker's sound and rumble. This file holds the four slots;
// the Remote's parts are listed in wiimote_emu_remote.h.
#include "wiimote_emu.h"

#include "runtime_log.h"
#include "wiimote_emu_remote.h"
#include "wiimote_host.h"

#include <array>
#include <mutex>
#include <vector>

namespace WiimoteEmu {
namespace {

using detail::Remote;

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

} // namespace

Bluetooth::RemoteHost& Slots() {
    static SlotRouter* router = new SlotRouter();   // never destroyed, as Wiimote::Host's manager
    return *router;
}

} // namespace WiimoteEmu
