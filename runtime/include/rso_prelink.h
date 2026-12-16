// RSO modules the translator prelinked at the address the game loads them to
// (recomp.yml inputs.rso): generated/rso_prelink.cpp, or runtime/cmake/rso_prelink_stub.cpp
// when it has not been generated. Read by the RSOLinkListFixed native (hle/os/os_rso.cpp).
#pragma once

#include <cstdint>

// A relocation of a module into its own code: the word, its type (4 ADDR16_LO, 6 ADDR16_HA) and the address it
// resolves to as the translator linked the module. Loaded elsewhere, the game writes the same with the difference.
struct GuestRsoRelocation {
    uint32_t word;
    uint32_t type;
    uint32_t value;
};

struct GuestRsoPrelink {
    const char* name;      // the module's short name (its build file name without extension)
    uint32_t load;         // where the translator linked the module file
    uint32_t bss;          // where it put the module's bss
    uint32_t codeAddress;  // one code section: its address once linked
    uint32_t codeWords;    // its size in words
    const uint32_t* code;  // its words as the translator linked them
    // The words of the section an import's relocation patches, ascending; bit 0 set on a branch (REL24). The game
    // links imports apart: RSOLinkJump points each branch at a trampoline (RSOMakeJumpCode) that jumps to the DOL
    // function, which the translator calls directly.
    const uint32_t* importWords;
    uint32_t importCount;
    uint32_t module;                          // the module's index: RsoLoadDelta(module) (guest_abi/rso_delta.h)
    const GuestRsoRelocation* relocations;    // the section's relocations into the module, ascending
    uint32_t relocationCount;
};

extern const uint32_t kGuestRsoPrelinkCount;
extern const GuestRsoPrelink kGuestRsoPrelinks[];
