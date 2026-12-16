#include "hle/dsp_regs.h"

#include "guest_interrupt_context.h"
#include "hle_stubs.h"
#include "memory.h"
#include "ppc_runtime.h"
#include "runtime_log.h"

#include <atomic>

namespace {

// DSPCSR bits (Dolphin's DSP.h, UDSPControl): the three interrupt flags are cleared by writing 1.
constexpr uint16_t kAiInterrupt = 0x0008;
constexpr uint16_t kAramInterrupt = 0x0020;
constexpr uint16_t kDspInterrupt = 0x0080;
constexpr uint16_t kInterruptFlags = kAiInterrupt | kAramInterrupt | kDspInterrupt;

constexpr uint32_t kOsInterruptDsp = 7;              // __OS_INTERRUPT_DSP_DSP
constexpr uint32_t kOsCurrentContextAddr = 0x800000D4u;
// A whole frame of JAudio2 is a reply per subframe; each reply's callback may send the next command, which
// raises the next interrupt at once. The cap only bounds a runaway exchange within one poll.
constexpr int kMaxInterruptsPerPoll = 64;

std::atomic<uint16_t> g_csr{0};
std::atomic<int> g_pending{0};
std::atomic<uint32_t> g_handler{0};
thread_local bool t_delivering = false;

} // namespace

bool DspRegs_Read16(uint32_t address, uint16_t& value) {
    if (address != kDspControlStatus) {
        return false;
    }
    value = g_csr.load(std::memory_order_relaxed);
    return true;
}

bool DspRegs_Write16(uint32_t address, uint16_t value) {
    if (address != kDspControlStatus) {
        return false;
    }
    uint16_t current = g_csr.load(std::memory_order_relaxed);
    uint16_t next = 0;
    do {
        next = static_cast<uint16_t>((value & ~kInterruptFlags) | (current & kInterruptFlags & ~value));
    } while (!g_csr.compare_exchange_weak(current, next, std::memory_order_relaxed));
    return true;
}

void DspRegs_SetInterruptHandler(uint32_t handler) {
    g_handler.store(handler, std::memory_order_relaxed);
}

void DspRegs_RaiseInterrupt() {
    g_pending.fetch_add(1, std::memory_order_relaxed);
}

namespace {
void Deliver(bool atSwitch) {
    const uint32_t handler = g_handler.load(std::memory_order_relaxed);
    if (handler == 0 || t_delivering || g_pending.load(std::memory_order_relaxed) == 0 ||
        (!atSwitch && !OS_HLE_InterruptsEnabled())) {
        return;
    }
    t_delivering = true;
    OS_HLE_BeginDeferredGuestCallbacks();
    try {
        for (int i = 0; i < kMaxInterruptsPerPoll && g_pending.load(std::memory_order_relaxed) > 0; ++i) {
            g_pending.fetch_sub(1, std::memory_order_relaxed);
            g_csr.fetch_or(kDspInterrupt, std::memory_order_relaxed);
            GuestInterruptCallbackContext interrupt;
            CpuContext* cpu = interrupt.get();
            cpu->gpr[3] = kOsInterruptDsp;
            cpu->gpr[4] = Memory::Read32(kOsCurrentContextAddr);
            InvokeIndirectCpu(handler, cpu);
        }
    } catch (...) {
        OS_HLE_EndDeferredGuestCallbacks();
        t_delivering = false;
        throw;
    }
    OS_HLE_EndDeferredGuestCallbacks();
    t_delivering = false;
}
} // namespace

void DspRegs_DeliverInterrupts() {
    Deliver(false);
}

void DspRegs_DeliverInterruptsAtSwitch() {
    Deliver(true);
}
