#include "gx_internal.h"
#include "runtime_log.h"
#include "hle_stubs.h"
#include "fiber_manager.h"
#include "guest_interrupt_context.h"
#include "gx_worker.h"

extern "C" void __GXSetSUTexRegs();
extern "C" void OSSleepThread_HLE_801aa9b8(CpuContext* ctx);
extern "C" int32_t OS__DisableInterrupts_801a65ac();
extern "C" int32_t OS__RestoreInterrupts_801a65d4(int32_t level);
void OS_HLE_WakeupThreadNoReschedule(CpuContext* ctx, uint32_t waitQueue);

// ============================================================================
// FIFO Write Helpers
// ============================================================================

extern "C" void GX_HLE_FIFO_WriteFloat(float val) {
    u32 raw; std::memcpy(&raw, &val, 4);
    try { GX_HLE_FIFO_Write32(raw); } catch (...) { RT_LOGF(RT_TAG_GX, "FIFO write float failed\n"); }
}

// Guest callbacks of the PE token and finish interrupts. No PE interrupt ever fires here: Aurora has
// consumed the commands when the call returns, so the callback runs where the GPU would have raised it,
// right after the token or the draw-done command is queued. Guest addresses; 0 means none.
namespace {
std::atomic<uint32_t> g_drawSyncCallback{0};
std::atomic<uint32_t> g_drawDoneCallback{0};

// The callback is guest code: it needs the calling thread's context (the persistent one is a fallback
// for host-only callers such as the tests) and clobbers only the volatile registers, as any call does.
void InvokeGuestCallback(uint32_t callback, uint32_t r3) {
    if (callback == 0) return;
    CpuContext* ctx = TryGetCpuContext();
    if (ctx) ctx->gpr[3] = r3;
    InvokeIndirectCpu(callback, ctx);
}

void SwapCallback(CpuContext* ctx, std::atomic<uint32_t>& slot) {
    const uint32_t previous = slot.exchange(ctx ? ctx->gpr[3] : 0u);
    if (ctx) ctx->gpr[3] = previous;
}
} // namespace

extern "C" void GX__SetDrawSync_8016ed08(uint32_t token) {
    try { uint32_t gd = Memory::Read32(kGXDataPtrAddr); if (gd) {
        if (Memory::Read32(gd + 0x5FCu)) GX__SetDirtyState_8016ee78();
        Memory::Write16(gd + 2, 0);
    } } catch (...) {}
    // GXTokenInterruptHandler passes the 16-bit token the PE read back.
    InvokeGuestCallback(g_drawSyncCallback.load(), token & 0xFFFFu);
}

extern "C" void GX__SetDrawSync_8016e9fc(uint32_t token) { GX__SetDrawSync_8016ed08(token); }
PPC_NATIVE_OVERRIDE_VOID(805CBE80, GX__SetDrawSync_8016e9fc, (uint32_t token), (token));

extern "C" void GX__FinishInterruptHandler_8016ed94() {
    try {
        uint32_t gd = Memory::Read32(kGXDataPtrAddr);
        if (gd) Memory::Write16(gd + 0x0Au, static_cast<uint16_t>(Memory::Read16(gd + 0x0Au) | 0x0008u));
        Memory::Write8(kGxDrawDoneFlagAddr, 1);
    } catch (...) {}
    InvokeGuestCallback(g_drawDoneCallback.load(), 0);
}
PPC_NATIVE_OVERRIDE_VOID(805CC3C0, GX__FinishInterruptHandler_8016ed94, (), ());

// GXSetDrawSyncCallback(cb) and GXSetDrawDoneCallback(cb) return the previous callback.
extern "C" void GX__SetDrawSyncCallback_805cc290(CpuContext* ctx) { SwapCallback(ctx, g_drawSyncCallback); }
PPC_NATIVE_OVERRIDE_VOID(805CC290, GX__SetDrawSyncCallback_805cc290, (CpuContext* ctx), (ctx));
extern "C" void GX__SetDrawDoneCallback_805cc370(CpuContext* ctx) { SwapCallback(ctx, g_drawDoneCallback); }
PPC_NATIVE_OVERRIDE_VOID(805CC370, GX__SetDrawDoneCallback_805cc370, (CpuContext* ctx), (ctx));

// GXSetDrawDone: GXDrawDone without the wait. The finish interrupt (flag and callback) follows at once.
extern "C" void GX__SetDrawDone_805cbf40() {
    GX_SYNC_INLINE(PerfStats::WaitSite::GXDrawDone);
    try { Memory::Write8(kGxDrawDoneFlagAddr, 0); } catch (...) {}
    GXDrawDone(); GX__FinishInterruptHandler_8016ed94();
}
PPC_NATIVE_OVERRIDE_VOID(805CBF40, GX__SetDrawDone_805cbf40, (), ());

// GXDrawDone sleeps on FinishQueue until the finish interrupt, so on the console the GPU's time is the other threads'
// time: a main thread that runs late never sleeps in its frame wait (MainLoopFramework's waitForTick), and the GPU
// wait is the only time SMG2's lower-priority threads get. Its galaxy load runs at priority 17 on a
// FunctionAsyncExecutor thread, below the main thread's 16: waiting on the host here kept that thread off the CPU for
// good (a black screen after "Start" when the CPU was busy; 0 OSSleepTicks and 40 GXDrawDone in 2 s). So when another
// thread is ready, the drain goes to the GX worker and this thread sleeps; GX_HLE_DeliverDrawDone raises the finish
// interrupt at the next scheduler point after the worker is done. With nothing else ready it still waits here.
namespace {
const uint32_t kGxFinishQueueAddr = MKW_GADDR(807D68A8);    // FinishQueue, r13-2680 in GXDrawDone
const uint32_t kOsRunQueueBitsAddr = MKW_GADDR(807D66F0);
const uint32_t kOsRescheduleAddr = MKW_GADDR(807D66E8);      // OSDisableScheduler nesting
constexpr uint32_t kOsCurrentContextAddr = 0x800000D4u;
constexpr uint32_t kOsCurrentThreadAddr = 0x800000E4u;
std::atomic<bool> g_drawDoneArrived{false};
thread_local bool t_deliveringDrawDone = false;

bool AnotherThreadCanRun() {
    try {
        const uint32_t thread = Memory::Read32(kOsCurrentThreadAddr);
        return GxWorker::ShouldDefer() && Fiber::GuestFiberManager::IsInitialized() && thread != 0 &&
               Memory::Read32(kOsCurrentContextAddr) == thread && Memory::Read32(kOsRescheduleAddr) == 0 &&
               Memory::Read32(kOsRunQueueBitsAddr) != 0 && !VI_HLE_IsAdvancingRetrace();
    } catch (...) {
        return false;
    }
}
} // namespace

bool GX_HLE_DeliverDrawDone() {
    if (t_deliveringDrawDone || !g_drawDoneArrived.exchange(false, std::memory_order_acq_rel)) {
        return false;
    }
    t_deliveringDrawDone = true;
    OS_HLE_BeginDeferredGuestCallbacks();
    try {
        GuestInterruptCallbackContext interrupt;
        GX__FinishInterruptHandler_8016ed94();
        OS_HLE_WakeupThreadNoReschedule(interrupt.get(), kGxFinishQueueAddr);
    } catch (...) {
        OS_HLE_EndDeferredGuestCallbacks();
        t_deliveringDrawDone = false;
        throw;
    }
    OS_HLE_EndDeferredGuestCallbacks();
    t_deliveringDrawDone = false;
    return true;
}

namespace OsHleInternal { extern std::atomic<uint32_t> g_drawDoneCalls; }
extern "C" void GX__DrawDone_8016eab0() {
    OsHleInternal::g_drawDoneCalls.fetch_add(1, std::memory_order_relaxed);
    VI_HLE_NoteDrawThread();
    if (AnotherThreadCanRun()) {
        try { Memory::Write8(kGxDrawDoneFlagAddr, 0); } catch (...) {}
        GxWorker::Submit([] {
            GXDrawDone();
            g_drawDoneArrived.store(true, std::memory_order_release);
        });
        CpuContext* cpu = TryGetCpuContext();
        if (cpu == nullptr) cpu = &GetPersistentCpuContext();
        const uint32_t savedR3 = cpu->gpr[3];
        const int32_t level = OS__DisableInterrupts_801a65ac();
        // A refused sleep (OSSleepThread returns without switching) would spin here: after a few, wait on the host.
        for (int sleeps = 0; Memory::Read8(kGxDrawDoneFlagAddr) == 0; ++sleeps) {
            if (sleeps >= 64 || !AnotherThreadCanRun()) {
                GxWorker::Sync(PerfStats::WaitSite::GXDrawDone);
                GX_HLE_DeliverDrawDone();
                break;
            }
            cpu->gpr[3] = kGxFinishQueueAddr;
            OSSleepThread_HLE_801aa9b8(cpu);
            GX_HLE_DeliverDrawDone();
        }
        OS__RestoreInterrupts_801a65d4(level);
        cpu->gpr[3] = savedR3;
        return;
    }
    GX_SYNC_INLINE(PerfStats::WaitSite::GXDrawDone);
    try { Memory::Write8(kGxDrawDoneFlagAddr, 0); } catch (...) {}
    GXDrawDone(); GX__FinishInterruptHandler_8016ed94();
}
PPC_NATIVE_OVERRIDE_VOID(805CBFF0, GX__DrawDone_8016eab0, (), ());

extern "C" void GX__PixModeSync_8016eb70() {
    try { uint32_t gd = Memory::Read32(kGXDataPtrAddr); if (gd) Memory::Write16(gd + 2, 0); } catch (...) {}
    GxWorker::Run([] { GXPixModeSync(); });
}
PPC_NATIVE_OVERRIDE_VOID(805CC0C0, GX__PixModeSync_8016eb70, (), ());

extern "C" void GX__TexModeSync_805cc0f0() {
    try { uint32_t gd = Memory::Read32(kGXDataPtrAddr); if (gd) Memory::Write16(gd + 2, 0); } catch (...) {}
    GxWorker::Run([] { GXTexModeSync(); });
}
PPC_NATIVE_OVERRIDE_VOID(805CC0F0, GX__TexModeSync_805cc0f0, (), ());

// ============================================================================
// Hardware Revision / Thread Query - No-ops
// ============================================================================

extern "C" void __GX__InitRevisionBits_8016b720() {}
PPC_NATIVE_OVERRIDE_VOID(805C92F0, __GX__InitRevisionBits_8016b720, (), ());

// ============================================================================
// Texture State Management - Aurora handles internally
// ============================================================================

extern "C" void __GX__SetSUTexRegs_801712f0() {
    GxWorker::Run([] { __GXSetSUTexRegs(); });
    try { uint32_t gd = Memory::Read32(kGXDataPtrAddr); if (gd) Memory::Write16(gd + 2, 0); } catch (...) {}
}
PPC_NATIVE_OVERRIDE_VOID(805CEA70, __GX__SetSUTexRegs_801712f0, (), ());

extern "C" void __GX__SetTmemConfig_80171458(uint32_t mode) {
    // TMEM layout configuration - Aurora manages internally
    (void)mode;
}
PPC_NATIVE_OVERRIDE_VOID(805CEBE0, __GX__SetTmemConfig_80171458, (uint32_t mode), (mode));

extern "C" void __GX__FlushTextureState_80171c28() {
    // BP texture state flush - Aurora handles via API
    try { uint32_t gd = Memory::Read32(kGXDataPtrAddr); if (gd) Memory::Write16(gd + 2, 0); } catch (...) {}
}
PPC_NATIVE_OVERRIDE_VOID(805CF3C0, __GX__FlushTextureState_80171c28, (), ());

// ============================================================================
// Copy Configuration - No-ops for features Aurora doesn't use
// ============================================================================

extern "C" void GX__SetDispCopyFrame2Field_8016f5f8(uint32_t f) {
    GxWorker::Run([f] { GXSetDispCopyFrame2Field(f); });
    try {
        const uint32_t gd = Memory::Read32(kGXDataPtrAddr);
        if (gd) {
            Memory::Write32(gd + 0x23Cu, (Memory::Read32(gd + 0x23Cu) & 0xFFFFCFFFu) | ((f & 3u) << 12));
            Memory::Write32(gd + 0x24Cu, Memory::Read32(gd + 0x24Cu) & 0xFFFFCFFFu);
        }
    } catch (...) {}
}
PPC_NATIVE_OVERRIDE_VOID(805CCC80, GX__SetDispCopyFrame2Field_8016f5f8, (uint32_t f), (f));

extern "C" void GX__SetCopyClamp_8016f618(uint32_t c) {
    GxWorker::Run([c] { GXSetCopyClamp(static_cast<GXFBClamp>(c)); });
    try {
        const uint32_t gd = Memory::Read32(kGXDataPtrAddr);
        if (gd) {
            const uint32_t clamp = c & 3u;
            Memory::Write32(gd + 0x23Cu, (Memory::Read32(gd + 0x23Cu) & 0xFFFFFFFCu) | clamp);
            Memory::Write32(gd + 0x24Cu, (Memory::Read32(gd + 0x24Cu) & 0xFFFFFFFCu) | clamp);
        }
    } catch (...) {}
}
PPC_NATIVE_OVERRIDE_VOID(805CCCA0, GX__SetCopyClamp_8016f618, (uint32_t c), (c));

extern "C" void GX__ClearBoundingBox_8016fecc() {
    GxWorker::Run([] { GXClearBoundingBox(); });
    try {
        const uint32_t gd = Memory::Read32(kGXDataPtrAddr);
        if (gd) Memory::Write16(gd + 2, 0);
    } catch (...) {}
}
PPC_NATIVE_OVERRIDE_VOID(805CD590, GX__ClearBoundingBox_8016fecc, (), ());

// ============================================================================
// FIFO/State Management - No-ops
// ============================================================================

extern "C" void GX__SetDirtyState_8016ee78() {
    try { uint32_t gd = Memory::Read32(kGXDataPtrAddr); if (gd) Memory::Write32(gd + 0x5FCu, 0); } catch (...) {}
}
PPC_NATIVE_OVERRIDE_VOID(805CC4B0, GX__SetDirtyState_8016ee78, (), ());

extern "C" void GX__ResetWriteGatherPipe_8016e6b0() {
    // WPAR reset - not needed on host
}
PPC_NATIVE_OVERRIDE_VOID(805CBB10, GX__ResetWriteGatherPipe_8016e6b0, (), ());

// ============================================================================
// FIFO state the game reads back (SMG2's DrawSyncManager and its GPU-hang alarm in MainLoopFramework)
// ============================================================================
// Aurora consumes each command as it is written, so the GPU is never behind: breakpoints, which SMG2 sets to keep
// the CPU at most two frames ahead, never trigger, the GP always reports idle and the metrics stay at zero.

extern "C" void GX__InvalidateVtxCache_805cb7a0() { GxWorker::Run([] { GXInvalidateVtxCache(); }); }
PPC_NATIVE_OVERRIDE_VOID(805CB7A0, GX__InvalidateVtxCache_805cb7a0, (), ());

extern "C" void GX__SetMisc_805cba30(uint32_t token, uint32_t value) {
    GxWorker::Run([token, value] { GXSetMisc(static_cast<GXMiscToken>(token), value); });
}
PPC_NATIVE_OVERRIDE_VOID(805CBA30, GX__SetMisc_805cba30, (uint32_t token, uint32_t value), (token, value));

namespace {
std::atomic<uint32_t> g_breakPtCallback{0};
}

extern "C" void GX__EnableBreakPt_805cabd0(uint32_t ptr) { (void)ptr; }
PPC_NATIVE_OVERRIDE_VOID(805CABD0, GX__EnableBreakPt_805cabd0, (uint32_t ptr), (ptr));
extern "C" void GX__DisableBreakPt_805cac70() {}
PPC_NATIVE_OVERRIDE_VOID(805CAC70, GX__DisableBreakPt_805cac70, (), ());
extern "C" void GX__SetBreakPtCallback_805cab80(CpuContext* ctx) { SwapCallback(ctx, g_breakPtCallback); }
PPC_NATIVE_OVERRIDE_VOID(805CAB80, GX__SetBreakPtCallback_805cab80, (CpuContext* ctx), (ctx));

// GXGetFifoPtrs(fifo, &read, &write): both at the guest FIFO's base, an empty FIFO. DrawSyncManager queues the write
// pointer as a breakpoint message, which it tells apart from tokens by being >= 0x80000000.
extern "C" void GX__GetFifoPtrs_805cab40(uint32_t fifo, uint32_t readOut, uint32_t writeOut) {
    (void)fifo;
    const uint32_t base = g_gxGuestFifoBase.load();
    if (readOut) Memory::Write32(readOut, base);
    if (writeOut) Memory::Write32(writeOut, base);
}
PPC_NATIVE_OVERRIDE_VOID(805CAB40, GX__GetFifoPtrs_805cab40, (uint32_t fifo, uint32_t readOut, uint32_t writeOut), (fifo, readOut, writeOut));

// GXGetGPStatus(&overhi, &underlow, &readIdle, &cmdIdle, &brkpt), each a GXBool byte.
extern "C" void GX__GetGPStatus_805caa60(uint32_t overhi, uint32_t underlow, uint32_t readIdle, uint32_t cmdIdle, uint32_t brkpt) {
    const std::pair<uint32_t, uint8_t> flags[] = {{overhi, 0}, {underlow, 0}, {readIdle, 1}, {cmdIdle, 1}, {brkpt, 0}};
    for (const auto& [addr, value] : flags) {
        if (addr) Memory::Write8(addr, value);
    }
}
PPC_NATIVE_OVERRIDE_VOID(805CAA60, GX__GetGPStatus_805caa60, (uint32_t overhi, uint32_t underlow, uint32_t readIdle, uint32_t cmdIdle, uint32_t brkpt), (overhi, underlow, readIdle, cmdIdle, brkpt));

extern "C" void GX__ReadXfRasMetric_805d1290(uint32_t xfWaitIn, uint32_t xfWaitOut, uint32_t rasBusy, uint32_t clocks) {
    for (uint32_t addr : {xfWaitIn, xfWaitOut, rasBusy, clocks}) {
        if (addr) Memory::Write32(addr, 0);
    }
}
PPC_NATIVE_OVERRIDE_VOID(805D1290, GX__ReadXfRasMetric_805d1290, (uint32_t xfWaitIn, uint32_t xfWaitOut, uint32_t rasBusy, uint32_t clocks), (xfWaitIn, xfWaitOut, rasBusy, clocks));

// GXAbortFrame resets a hung GPU. Only MainLoopFramework's alarm calls it, when GXDrawDone takes too long: here that
// means the host stalled, and there is no GPU FIFO to reset.
extern "C" void GX__AbortFrame_805cbcc0() { RT_LOGF(RT_TAG_GX, "GXAbortFrame: the game's GPU-hang alarm fired\n"); }
PPC_NATIVE_OVERRIDE_VOID(805CBCC0, GX__AbortFrame_805cbcc0, (), ());
