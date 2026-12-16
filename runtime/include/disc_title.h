// disc_title.h - the upper half of the disc's title id (its kind: 00010000 for a disc game), from the disc's TMD.
//
// The NAND keeps a title's saves under /title/<hi>/<lo>/data and ES reports the id to the game, so both must agree
// with the disc: SB4E01's TMD says 00010000 53423445 ("SB4E"). The lower half is the game code (GuestRegion). Read
// once from <dvd root>/tmd.bin (title id at 0x18C, big endian); 00010000 when the file is missing.
#pragma once

#include "runtime_config.h"

#include <cstdint>
#include <fstream>

inline uint32_t DiscTitleIdHi() {
    static const uint32_t hi = [] {
        constexpr uint32_t kDiscGame = 0x00010000;
        const auto root = RuntimeConfigFile::ResolvedDvdRoot();
        if (root.empty()) {
            return kDiscGame;
        }
        std::ifstream tmd(root / "tmd.bin", std::ios::binary);
        unsigned char bytes[4] = {};
        if (!tmd.seekg(0x18C) || !tmd.read(reinterpret_cast<char*>(bytes), sizeof bytes)) {
            return kDiscGame;
        }
        return static_cast<uint32_t>(bytes[0]) << 24 | static_cast<uint32_t>(bytes[1]) << 16 |
               static_cast<uint32_t>(bytes[2]) << 8 | bytes[3];
    }();
    return hi;
}
