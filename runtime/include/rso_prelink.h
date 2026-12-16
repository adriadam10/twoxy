// RSO modules the translator prelinked at the address the game loads them to
// (recomp.yml inputs.rso): generated/rso_prelink.cpp, or runtime/cmake/rso_prelink_stub.cpp
// when it has not been generated. Read by the RSOLinkListFixed native (hle/os/os_rso.cpp).
#pragma once

#include <cstdint>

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
};

extern const uint32_t kGuestRsoPrelinkCount;
extern const GuestRsoPrelink kGuestRsoPrelinks[];
