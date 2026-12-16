// RSO modules: the translator prelinks each module of recomp.yml inputs.rso at an address the game
// may load it to and translates that code (Translator.Core/Parsing/Rso). Both addresses come from
// the game's heap and move with what it loaded before (SMG2's HomeButtonMenuWrapperRSO: +0x40 in
// French, +0x80 in Spanish), so the translated code follows the load delta these natives set
// (guest_abi/rso_delta.h). They wrap the SDK's linker and compare what it writes with the prelinked
// copy (generated/rso_prelink.cpp) moved by that delta; a difference stops the game with the
// addresses, since translated code that is not the code in memory would fail far from the cause.
//   RSOLinkListFixed(module, bss, fixed) (Garigari's LinkList, 0x80550D10, reached from
//   RSOLinkList): every code word except the ones an import patches.
//   RSOLinkJump(module, static, buffer) (0x805510D0): each import branch, which the game points at
//   a trampoline RSOMakeJumpCode wrote (stw r12,4(r1); lis r12,hi; addi r12,r12,lo; mtctr r12;
//   lwz r12,4(r1); bctr), must end at the DOL function the translated code calls directly.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

#include "guest_function_imports.h"
#include "hle_stubs.h"
#include "memory.h"
#include "ppc_runtime.h"
#include "rso_prelink.h"
#include "runtime_log.h"
#include "system_bridge.h"

namespace {

// After RSOLocateObject the header holds addresses: the name at +0x10, its length at +0x14.
std::string ModuleName(uint32_t module) {
    const uint32_t name = Memory::Read32(module + 0x10);
    const uint32_t size = Memory::Read32(module + 0x14);
    std::string text;
    for (uint32_t i = 0; i < size && i < 256; ++i) {
        text.push_back(static_cast<char>(Memory::Read8(name + i)));
    }
    return text;
}

bool SameModule(const std::string& linkedName, const char* prelinkName) {
    // The header names the build file ("…\\HomeButtonMenuWrapperRSO.plf"); the table, its stem.
    const std::string stem(prelinkName);
    const size_t slash = linkedName.find_last_of("/\\");
    const std::string file = slash == std::string::npos ? linkedName : linkedName.substr(slash + 1);
    return file.compare(0, stem.size(), stem) == 0 && (file.size() == stem.size() || file[stem.size()] == '.');
}

bool IsImportWord(const GuestRsoPrelink& prelink, uint32_t address) {
    const uint32_t* end = prelink.importWords + prelink.importCount;
    const uint32_t* at = std::lower_bound(prelink.importWords, end, address,
                                          [](uint32_t entry, uint32_t value) { return (entry & ~3u) < value; });
    return at != end && (*at & ~3u) == address;
}

// The target of the b/bl at `address` whose word is `word` (relative: AA is never set in linked code).
uint32_t BranchTarget(uint32_t address, uint32_t word) {
    const int32_t displacement = static_cast<int32_t>((word & 0x03FFFFFCu) << 6) >> 6;
    return address + static_cast<uint32_t>(displacement);
}

// Where a branch to `target` ends: through an RSOMakeJumpCode trampoline, at the address it loads.
uint32_t ThroughTrampoline(uint32_t target) {
    const uint32_t hi = Memory::Read32(target + 4);
    const uint32_t lo = Memory::Read32(target + 8);
    if (Memory::Read32(target) == 0x91810004u && (hi >> 16) == 0x3D80u && (lo >> 16) == 0x398Cu &&
        Memory::Read32(target + 12) == 0x7D8903A6u && Memory::Read32(target + 16) == 0x81810004u &&
        Memory::Read32(target + 20) == 0x4E800420u) {
        return ((hi & 0xFFFFu) << 16) + static_cast<uint32_t>(static_cast<int16_t>(lo & 0xFFFFu));
    }
    return target;
}

[[noreturn]] void StopOnMismatch(CpuContext* ctx, const std::string& details) {
    RT_LOG(RT_TAG_OS) << "RSO prelink mismatch: " << details << std::endl;
    if (ctx) {
        SystemBridge::DumpCpuState(ctx);
    }
    RuntimeCrash::WriteCrashArtifacts("rso-prelink", details);
    SetRuntimeExitCode(EXIT_FAILURE);
    ShowRuntimeFatalPopup("an RSO module was not linked where or as the translator linked it", details);
    MarkFatalErrorReported();
    std::exit(EXIT_FAILURE);
}

// Up to eight differing words, so one run shows the pattern.
struct Differences {
    uint32_t count = 0;
    std::ostringstream first;
    void Add(uint32_t address, uint32_t game, uint32_t prelinked) {
        if (count++ < 8) {
            first << std::hex << " 0x" << address << " (game 0x" << game << ", prelinked 0x" << prelinked << ")";
        }
    }
};

// The word the game's linker writes at a relocation into the module, loaded `delta` away from the linked address:
// the relocated half of the linked word, recomputed.
uint32_t RelocatedWord(uint32_t linked, const GuestRsoRelocation& relocation, uint32_t delta) {
    const uint32_t value = relocation.value + delta;
    const uint32_t half = relocation.type == 6u ? ((value + 0x8000u) >> 16) & 0xFFFFu : value & 0xFFFFu;
    return (linked & 0xFFFF0000u) | half;
}

}  // namespace

uint32_t g_guestRsoLoadDelta[kGuestRsoMaxModules] = {};
GuestRsoMovedRange g_guestRsoMoved[kGuestRsoMaxMoved] = {};
uint32_t g_guestRsoMovedCount = 0;

extern "C" void RSOLinkListFixed_HLE_80550d10(CpuContext* ctx) {
    const uint32_t module = ctx->gpr[3];
    const uint32_t bss = ctx->gpr[4];
    MKW_GUEST_FUNC(80550D10)(ctx);
    if (ctx->gpr[3] == 0) {
        return;  // not linked (bad module); the game handles it
    }

    const std::string name = ModuleName(module);
    bool known = false;
    for (uint32_t i = 0; i < kGuestRsoPrelinkCount; ++i) {
        const GuestRsoPrelink& prelink = kGuestRsoPrelinks[i];
        if (!prelink.code || !SameModule(name, prelink.name)) {
            continue;
        }
        known = true;
        // Loaded elsewhere, the translated code follows (rso_delta.h) as long as the module and its bss moved
        // together: one high half may serve both, as the translator linked them
        const uint32_t delta = module - prelink.load;
        if (bss - prelink.bss != delta || prelink.module >= kGuestRsoMaxModules) {
            std::ostringstream os;
            os << name << " linked at module 0x" << std::hex << module << ", bss 0x" << bss
               << "; prelinked at module 0x" << prelink.load << ", bss 0x" << prelink.bss
               << ": the module and its bss moved by different amounts (recomp.yml inputs.rso)";
            StopOnMismatch(ctx, os.str());
        }
        g_guestRsoLoadDelta[prelink.module] = delta;
        if (delta != 0) {
            bool listed = false;
            for (uint32_t m = 0; m < g_guestRsoMovedCount; ++m) {
                if (g_guestRsoMoved[m].start == prelink.codeAddress + delta) listed = true;
            }
            if (!listed && g_guestRsoMovedCount < kGuestRsoMaxMoved) {
                g_guestRsoMoved[g_guestRsoMovedCount++] = {prelink.codeAddress + delta, prelink.codeWords * 4, delta};
            }
        }
        Differences differences;
        uint32_t r = 0;   // the next relocation into the module (ascending)
        for (uint32_t k = 0; k < prelink.codeWords; ++k) {
            const uint32_t address = prelink.codeAddress + 4 * k;   // as linked
            const uint32_t game = Memory::Read32(address + delta);
            uint32_t expected = prelink.code[k];
            while (r < prelink.relocationCount && prelink.relocations[r].word < address) ++r;
            if (r < prelink.relocationCount && prelink.relocations[r].word == address) {
                expected = RelocatedWord(expected, prelink.relocations[r], delta);
            }
            if (game != expected && !IsImportWord(prelink, address)) {
                differences.Add(address + delta, game, expected);
            }
        }
        if (differences.count != 0) {
            std::ostringstream os;
            os << name << ": " << std::dec << differences.count << " of " << prelink.codeWords
               << " code words (imports aside) differ from the prelinked ones:" << differences.first.str();
            StopOnMismatch(ctx, os.str());
        }
        RT_LOG(RT_TAG_OS) << "RSO " << prelink.name << ": linked at 0x" << std::hex << module << ", bss 0x" << bss
                          << " (0x" << delta << " from the translator's), code 0x" << prelink.codeAddress + delta
                          << "+" << std::dec << prelink.codeWords << " words as prelinked with "
                          << prelink.relocationCount << " relocations recomputed (" << prelink.importCount
                          << " import words checked at RSOLinkJump)" << std::endl;
    }
    if (!known) {
        RT_LOG(RT_TAG_OS) << "RSO " << name << " linked at 0x" << std::hex << module
                          << " is not prelinked (recomp.yml inputs.rso): its code is not translated" << std::endl;
    }
}

REGISTER_NATIVE_FUNCTION_AS(0x80550D10, RSOLinkListFixed_HLE_80550d10, "RSOLinkListFixed_HLE_80550d10");

extern "C" void RSOLinkJump_HLE_805510d0(CpuContext* ctx) {
    const uint32_t module = ctx->gpr[3];
    MKW_GUEST_FUNC(805510D0)(ctx);

    for (uint32_t i = 0; i < kGuestRsoPrelinkCount; ++i) {
        const GuestRsoPrelink& prelink = kGuestRsoPrelinks[i];
        const uint32_t delta = prelink.module < kGuestRsoMaxModules ? g_guestRsoLoadDelta[prelink.module] : 0;
        if (!prelink.code || prelink.load + delta != module) {
            continue;
        }
        Differences differences;
        uint32_t branches = 0;
        for (uint32_t k = 0; k < prelink.importCount; ++k) {
            if ((prelink.importWords[k] & 1u) == 0) {
                continue;  // an address built with lis/addi: the translated code folds the DOL one in
            }
            ++branches;
            const uint32_t address = prelink.importWords[k] & ~3u;   // as linked
            const uint32_t game = Memory::Read32(address + delta);
            const uint32_t prelinked = prelink.code[(address - prelink.codeAddress) / 4];
            const bool sameKind = (game >> 26) == 18 && (game & 3u) == (prelinked & 3u);
            if (!sameKind ||
                ThroughTrampoline(BranchTarget(address + delta, game)) != BranchTarget(address, prelinked)) {
                differences.Add(address + delta, game, prelinked);
            }
        }
        if (differences.count != 0) {
            std::ostringstream os;
            os << prelink.name << ": " << std::dec << differences.count << " of " << branches
               << " import branches do not end at the DOL function the translator linked:" << differences.first.str();
            StopOnMismatch(ctx, os.str());
        }
        RT_LOG(RT_TAG_OS) << "RSO " << prelink.name << ": " << std::dec << branches
                          << " import branches end at the prelinked DOL functions" << std::endl;
    }
}

REGISTER_NATIVE_FUNCTION_AS(0x805510D0, RSOLinkJump_HLE_805510d0, "RSOLinkJump_HLE_805510d0");
