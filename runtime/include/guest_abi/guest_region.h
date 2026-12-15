#pragma once

// Guest addresses are written as Super Mario Galaxy 2 USA (SB4E01) addresses.
//
//   MKW_GADDR(805BCDF0)       that guest address
//   MKW_GADDR_CT(805BCDF0)    same, as a constant expression; translated code only
//
// Wiicompiled named every address by its Mario Kart Wii PAL identity and mapped it to the other
// Mario Kart Wii regions through guest_versions.inc. twoxy moved the runtime to SB4E01 addresses
// once (tools/symbols/runtime_addresses.py), so the mapping is the identity; the macro and function
// names stay so that Wiicompiled's changes still merge.

#include <cstddef>
#include <cstdint>

namespace GuestRegion {

enum class Id : uint8_t {
    Pal = 0, // the only region: SB4E01 (the name stays for the translator's region index)
    NtscU = 1,
    NtscJ = 2,
};
inline constexpr size_t kCount = 3;

struct Row {
    uint32_t address[kCount];

    constexpr uint32_t In(Id region) const { return address[static_cast<size_t>(region)]; }
};

constexpr Row RowOf(uint32_t address) { return Row{{address, address, address}}; }

} // namespace GuestRegion

// Defined by runtime/game for the translated region.
extern "C" const uint8_t kMkwGuestRegion;

namespace GuestRegion {

inline Id Current() noexcept { return static_cast<Id>(kMkwGuestRegion); }

template <uint32_t Address_>
inline uint32_t Address() noexcept {
    return Address_;
}

template <uint32_t Address_>
inline bool Is(uint32_t target) noexcept {
    return target == Address_;
}

// For hand-written registrations.
inline uint32_t Translate(uint32_t address) noexcept { return address; }

struct Facts {
    const char* gameId;
    char letter;
    uint32_t gameCode;
    uint32_t viTvFormat;
    uint32_t mem1ArenaLo; // the stack top __init_registers sets in r1 (0x80004284)
    // setting.txt defaults for a new NAND
    const char* area;
    const char* model;
    const char* productCode;
    const char* video;
    const char* gameRegion;
};

inline constexpr Facts kFacts = {"SB4E01", 'E', 0x53423445u, 0u, 0x807F3188u,
                                 "USA",    "RVL-001(USA)", "LU", "NTSC", "US"};

inline const Facts& CurrentFacts() noexcept { return kFacts; }

} // namespace GuestRegion

#define MKW_GADDR(address) (::GuestRegion::Address<0x##address##u>())

// A Mario Kart Wii PAL address with no SB4E01 counterpart found yet (runtime_addresses.py). It
// yields an address outside MEM1 and MEM2, 0xFFFF in the high half and the Mario Kart Wii low half,
// so it never matches a real one and a stray access is recognisable in a fault log.
#define MKW_UNMAPPED(mkw_pal) (0xFFFF0000u | (0x##mkw_pal##u & 0xFFFFu))

#if defined(MKW_TRANSLATED_GUEST_REGION)
#define MKW_GADDR_CT(address) (0x##address##u)
#endif
