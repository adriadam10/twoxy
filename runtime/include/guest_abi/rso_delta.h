// Where the game loaded each prelinked RSO module against where the translator linked it (recomp.yml inputs.rso).
// The game loads a module where its file loader left it (SMG2's HomeButtonMenuWrapperRSO moves with the language's
// LocalizeData files), so the translated code adds RsoLoadDelta(module) to each high half of an address in the
// module (the translator's RsoRelocatable) and the dispatcher takes a moved module's real addresses back to the
// linked ones its functions are registered at. Set by the RSOLinkListFixed native (hle/os/os_rso.cpp).
#pragma once

#include <cstdint>

inline constexpr uint32_t kGuestRsoMaxModules = 8;
inline constexpr uint32_t kGuestRsoMaxMoved = 16;

// The real code ranges of the modules loaded away from their linked address, and the difference.
struct GuestRsoMovedRange {
    uint32_t start;
    uint32_t size;
    uint32_t delta;
};

extern uint32_t g_guestRsoLoadDelta[kGuestRsoMaxModules];
extern GuestRsoMovedRange g_guestRsoMoved[kGuestRsoMaxMoved];
extern uint32_t g_guestRsoMovedCount;

inline uint32_t RsoLoadDelta(int module) { return g_guestRsoLoadDelta[module]; }

// A guest address in a moved module's code, as the translator linked it; any other address as it is. Before every
// lookup of a translated function by address: shifted by less than a function, a real address could otherwise name
// another function of the module.
inline uint32_t RsoLinkedAddress(uint32_t address) {
    for (uint32_t i = 0; i < g_guestRsoMovedCount; ++i) {
        if (address - g_guestRsoMoved[i].start < g_guestRsoMoved[i].size) {
            return address - g_guestRsoMoved[i].delta;
        }
    }
    return address;
}
