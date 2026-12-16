// RSO modules: the translator prelinks each module of recomp.yml inputs.rso at the address the
// game loads it to and translates that code (Translator.Core/Parsing/Rso). Both addresses come
// from the game's heap, so these natives wrap the SDK's linker and compare what it writes with the
// prelinked copy (generated/rso_prelink.cpp); a difference stops the game with the real addresses,
// since translated code that is not the code in memory would fail far from the cause.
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

}  // namespace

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
        if (module != prelink.load || bss != prelink.bss) {
            std::ostringstream os;
            os << name << " linked at module 0x" << std::hex << module << ", bss 0x" << bss
               << "; prelinked at module 0x" << prelink.load << ", bss 0x" << prelink.bss
               << " (recomp.yml inputs.rso load_address / bss_address)";
            StopOnMismatch(ctx, os.str());
        }
        Differences differences;
        for (uint32_t k = 0; k < prelink.codeWords; ++k) {
            const uint32_t address = prelink.codeAddress + 4 * k;
            const uint32_t game = Memory::Read32(address);
            if (game != prelink.code[k] && !IsImportWord(prelink, address)) {
                differences.Add(address, game, prelink.code[k]);
            }
        }
        if (differences.count != 0) {
            std::ostringstream os;
            os << name << ": " << std::dec << differences.count << " of " << prelink.codeWords
               << " code words (imports aside) differ from the prelinked ones:" << differences.first.str();
            StopOnMismatch(ctx, os.str());
        }
        RT_LOG(RT_TAG_OS) << "RSO " << prelink.name << ": linked at 0x" << std::hex << module << ", bss 0x" << bss
                          << ", code 0x" << prelink.codeAddress << "+" << std::dec << prelink.codeWords
                          << " words as prelinked (" << prelink.importCount << " import words checked at RSOLinkJump)"
                          << std::endl;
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
        if (!prelink.code || prelink.load != module) {
            continue;
        }
        Differences differences;
        uint32_t branches = 0;
        for (uint32_t k = 0; k < prelink.importCount; ++k) {
            if ((prelink.importWords[k] & 1u) == 0) {
                continue;  // an address built with lis/addi: the translated code folds the DOL one in
            }
            ++branches;
            const uint32_t address = prelink.importWords[k] & ~3u;
            const uint32_t game = Memory::Read32(address);
            const uint32_t prelinked = prelink.code[(address - prelink.codeAddress) / 4];
            const bool sameKind = (game >> 26) == 18 && (game & 3u) == (prelinked & 3u);
            if (!sameKind ||
                ThroughTrampoline(BranchTarget(address, game)) != BranchTarget(address, prelinked)) {
                differences.Add(address, game, prelinked);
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
