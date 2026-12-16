// stage_jump.cpp - TWOXY_STAGE=Galaxy[:scenario]: the file just picked on the file select screen goes straight into
// that stage instead of where its progress says, so a test reaches a galaxy in seconds.
//
// GameSequenceFunction::requestChangeStageAfterFileSelect (0x804D62C0) decides where a picked file starts: the
// prologue for a new file, Starship Mario after that. A native replaces the whole function (the translator emits no
// body for it), so the native also does what the game does when TWOXY_STAGE is unset, call for call, as the DOL has
// it (tools/symbols/disasm.py 804D62C0). With TWOXY_STAGE it enters the stage the way the game's own callers do:
//   - Galaxy alone: requestChangeScenarioSelect(name), the star select screen (fn_804F6FE0's path for a galaxy);
//   - Galaxy:N: scenario N with no star select, as fn_804D6610 enters a stage: the in-stage result reset,
//     fn_804D8460(name, N, -1, null) and GameSequenceInGame::setInStage(name).
// Stage names are the files of the disc's StageData/ (StageData/RedBlueExGalaxy -> RedBlueExGalaxy). Only the first
// pick of the run jumps; a later one (back to the file select) follows the file's progress.
#include "hle_stubs.h"
#include "memory.h"
#include "runtime_config.h"
#include "runtime_log.h"
#include "guest_abi/dispatch.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

// Functions of SB4E01 (Garigari's symbols.txt) the decision calls.
constexpr uint32_t kSetInGame = 0x804B3100;                     // GameSequence::setInGame
constexpr uint32_t kResetPlayResultHolders = 0x804D7BA0;        // GameSequenceFunction::resetPlayResultHolders
constexpr uint32_t kIsOnNormalEnding = 0x800248B0;              // MR::isOnGameEventFlagNormalEnding
constexpr uint32_t kForceMarioPlayer = 0x804D3010;              // GameDataFunction::forceMarioPlayer
constexpr uint32_t kIsOnGameEventFlag = 0x804D2D50;             // GameDataFunction::isOnGameEventFlag
constexpr uint32_t kOffGameEventFlag = 0x804D2D10;              // GameDataFunction::offGameEventFlag
constexpr uint32_t kCalcCurrentPowerStarNum = 0x804D26E0;       // GameDataFunction::calcCurrentPowerStarNum
constexpr uint32_t kIsWorld1Entered = 0x804D4010;               // GameDataFunction::isOnGameEventFlagWorld1Entered
constexpr uint32_t kRequestChangeStage = 0x804D8410;            // GameSequenceFunction::requestChangeStage
constexpr uint32_t kRequestChangeStageMarioFaceShip = 0x804D63F0;
constexpr uint32_t kRequestChangeScenarioSelect = 0x804D68D0;   // GameSequenceFunction::requestChangeScenarioSelect
constexpr uint32_t kRequestChangeStageNoSelect = 0x804D8460;    // fn_804D8460: requestChangeStage, flag 0
constexpr uint32_t kGetGameSequenceInGame = 0x804D59E0;
constexpr uint32_t kSetOpening = 0x804B3ED0;                    // GameSequenceInGame::setOpening
constexpr uint32_t kSetInStage = 0x804B3F00;                    // GameSequenceInGame::setInStage
constexpr uint32_t kGetPlayResultMarioFaceShipHolder = 0x804B3F70;
constexpr uint32_t kGetPlayResultWorldMapHolder = 0x804B3F80;
constexpr uint32_t kGetPlayResultInStageHolder = 0x804B3F90;
constexpr uint32_t kResetPlayResultInStage = 0x804C8D70;        // PlayResultInStageHolder::reset

// The function's string table (r31 in the original) and its entries.
constexpr uint32_t kStrings = 0x806FFC60;
constexpr uint32_t kFlagGameOverEnded = kStrings + 56;          // "ゲームオーバーで終了"
constexpr uint32_t kFlagOpeningDone = kStrings + 92;            // "オープニング実行"
constexpr uint32_t kPeachCastleGalaxy = kStrings + 112;         // "PeachCastleGalaxy", the prologue
// SDA offset of the game system pointer (lwz r3,-25980(r13)): +12 -> the sequence director -> [0] GameSequence.
constexpr int32_t kGameSystemSda = -25980;

uint32_t Call(CpuContext* ctx, uint32_t function, uint32_t r3 = 0, uint32_t r4 = 0, uint32_t r5 = 0, uint32_t r6 = 0) {
    ctx->gpr[3] = r3;
    ctx->gpr[4] = r4;
    ctx->gpr[5] = r5;
    ctx->gpr[6] = r6;
    InvokeIndirectCpu(function, ctx);
    return ctx->gpr[3];
}

uint32_t InGame(CpuContext* ctx) { return Call(ctx, kGetGameSequenceInGame); }

struct Target {
    std::string stage;
    int scenario = -1;   // -1: the star select screen
};

// TWOXY_STAGE, else Config.toml's [hacks] stage (the launcher's Hacks tab), read once; empty stage when unset.
const Target& Wanted() {
    static const Target target = [] {
        Target t;
        const char* env = std::getenv("TWOXY_STAGE");   // set, even empty, it wins: test runs keep their own
        const std::string value = env ? env : RuntimeConfigFile::HackStage();
        if (value.empty()) {
            return t;
        }
        t.stage = value;
        if (const size_t colon = t.stage.find(':'); colon != std::string::npos) {
            t.scenario = std::atoi(t.stage.c_str() + colon + 1);
            t.stage.resize(colon);
        }
        if (t.stage.size() > 47) {   // PlayResultInStageHolder keeps 48 bytes
            RT_LOGF("stage", "TWOXY_STAGE %s is longer than a stage name, ignored\n", value.c_str());
            t.stage.clear();
        }
        return t;
    }();
    return target;
}

// The game's own decision, as the DOL has it.
void AfterFileSelectAsTheGame(CpuContext* ctx) {
    if (!Call(ctx, kIsOnGameEventFlag, kFlagOpeningDone)) {
        Call(ctx, kRequestChangeStage, kPeachCastleGalaxy, 1, static_cast<uint32_t>(-1), 0);
        Call(ctx, kSetOpening, InGame(ctx));
        return;
    }
    const uint32_t stars = Call(ctx, kCalcCurrentPowerStarNum);
    if (stars == 0) {
        Call(ctx, kRequestChangeStage, kPeachCastleGalaxy, 3, static_cast<uint32_t>(-1), 0);
        Call(ctx, kSetOpening, InGame(ctx));
        return;
    }
    if (stars == 1 && Call(ctx, kIsWorld1Entered)) {
        Memory::Write8(Call(ctx, kGetPlayResultMarioFaceShipHolder, InGame(ctx)) + 18, 1);
        Call(ctx, kRequestChangeStageMarioFaceShip, 0, 1);
        return;
    }
    if (Call(ctx, kIsOnGameEventFlag, kFlagGameOverEnded)) {
        Memory::Write8(Call(ctx, kGetPlayResultWorldMapHolder, InGame(ctx)) + 548, 1);
        Call(ctx, kOffGameEventFlag, kFlagGameOverEnded);
    }
    Memory::Write8(Call(ctx, kGetPlayResultMarioFaceShipHolder, InGame(ctx)) + 18, 1);
    Memory::Write8(Call(ctx, kGetPlayResultWorldMapHolder, InGame(ctx)) + 549, 1);
    Call(ctx, kRequestChangeStageMarioFaceShip, 0, static_cast<uint32_t>(-1));
}

void JumpTo(CpuContext* ctx, const Target& target) {
    // The name lives in a guest stack frame for the calls: every callee copies it (SceneControlInfo::setStage and
    // PlayResultInStageHolder::setStageName both snprintf/copyString it).
    const uint32_t sp = ctx->gpr[1];
    const uint32_t frame = (sp - 0x60) & ~0xFu;
    const uint32_t name = frame + 0x10;
    Memory::Write32(frame, sp);   // back chain
    for (size_t i = 0; i <= target.stage.size(); ++i) {
        Memory::Write8(name + static_cast<uint32_t>(i), static_cast<uint8_t>(target.stage.c_str()[i]));
    }
    ctx->gpr[1] = frame;
    if (target.scenario < 0) {
        Call(ctx, kRequestChangeScenarioSelect, name);
    } else {
        Call(ctx, kResetPlayResultInStage, Call(ctx, kGetPlayResultInStageHolder, InGame(ctx)));
        Call(ctx, kRequestChangeStageNoSelect, name, static_cast<uint32_t>(target.scenario), static_cast<uint32_t>(-1), 0);
        Call(ctx, kSetInStage, InGame(ctx), name);
    }
    ctx->gpr[1] = sp;
    RT_LOGF("stage", "TWOXY_STAGE: %s scenario %d\n", target.stage.c_str(), target.scenario);
}

} // namespace

extern "C" void GameSequenceFunction_requestChangeStageAfterFileSelect_HLE(CpuContext* ctx) {
    static bool jumped = false;
    const uint32_t lr = ctx->lr;
    const uint32_t gameSequence =
        Memory::Read32(Memory::Read32(Memory::Read32(ctx->gpr[13] + kGameSystemSda) + 12));
    Call(ctx, kSetInGame, gameSequence);
    Call(ctx, kResetPlayResultHolders);
    if (Call(ctx, kIsOnNormalEnding)) {
        Call(ctx, kForceMarioPlayer);
    }
    const Target& target = Wanted();
    if (!target.stage.empty() && !jumped) {
        jumped = true;
        JumpTo(ctx, target);
    } else {
        AfterFileSelectAsTheGame(ctx);
    }
    ctx->lr = lr;
}
PPC_NATIVE_OVERRIDE_VOID(804D62C0, GameSequenceFunction_requestChangeStageAfterFileSelect_HLE, (CpuContext* ctx), (ctx));
