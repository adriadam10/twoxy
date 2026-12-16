// TWOXY_CHECK_RUNQUEUE: scheduler diagnostics run at every SelectThread (os_scheduler.cpp).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "abi_bridge.h"
#include "game_clock.h"
#include "memory.h"
#include "os_internal.h"
#include "runtime_log.h"

// TWOXY_CHECK_RUNQUEUE: a run queue with threads and no RunQueueBits bit (or the reverse) is logged once per
// priority with the guest return address of this SelectThread and of the last one that found the queues coherent; a
// ready thread whose bit is lost never runs again.
namespace OsHleInternal {
std::atomic<uint32_t> g_sleepTicksCalls{0};
std::atomic<uint32_t> g_drawDoneCalls{0};
}

void OsHleInternal::CheckRunQueue(const CpuContext* cpu)
{
    static const bool enabled = std::getenv("TWOXY_CHECK_RUNQUEUE") != nullptr;
    if (!enabled) {
        return;
    }
    static uint32_t lastCoherentLr = 0;
    static uint32_t reported = 0;
    const uint32_t bits = ::Memory::Read32(kSchedulerPendingFlagAddr);
    bool coherent = true;
    for (uint32_t prio = 0; prio < 32; ++prio) {
        const uint32_t head = ::Memory::Read32(kThreadQueueArrayAddr + prio * 8u);
        const bool bit = (bits & (1u << (31u - prio))) != 0;
        if ((head != 0) == bit) {
            continue;
        }
        coherent = false;
        if ((reported & (1u << prio)) == 0) {
            reported |= 1u << prio;
            RT_LOGF(RT_TAG_OS, "runqueue: prio %u head 0x%08X bit %d (RunQueueBits 0x%08X) at lr 0x%08X running 0x%08X, "
                    "last coherent at lr 0x%08X\n", prio, head, bit ? 1 : 0, bits, cpu->lr,
                    ::Memory::Read32(kOSRunningContextAddr), lastCoherentLr);
        }
    }
    if (coherent) {
        lastCoherentLr = cpu->lr;
    }

    // Starvation: a priority whose run queue stays non-empty while another thread runs, for TWOXY_CHECK_RUNQUEUE
    // milliseconds of game time (a number; 2000 otherwise). The running thread's guest call chain (back chain from r1,
    // saved LR at frame+4) is logged when a wait crosses it (ten per priority), and the whole wait when it ends (forty
    // in all), seen from SelectThread calls only.
    static const auto threshold = [] {
        const long ms = std::strtol(std::getenv("TWOXY_CHECK_RUNQUEUE"), nullptr, 10);
        return std::chrono::milliseconds(ms > 0 ? ms : 2000);
    }();
    static GameClock::clock::time_point readySince[32];
    static uint32_t sleepsAtReady[32];
    static uint32_t drawsAtReady[32];
    static uint8_t crossed[32];
    static bool over[32];
    static uint32_t endsReported = 0;
    const auto now = GameClock::clock::now();
    for (uint32_t prio = 0; prio < 32; ++prio) {
        if ((bits & (1u << (31u - prio))) == 0) {
            if (over[prio] && endsReported < 40) {
                ++endsReported;
                RT_LOGF(RT_TAG_OS, "runqueue: prio %u waited %lld ms ready\n", prio,
                        static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                            now - readySince[prio]).count()));
            }
            over[prio] = false;
            readySince[prio] = {};
            continue;
        }
        if (readySince[prio] == GameClock::clock::time_point{}) {
            readySince[prio] = now;
            sleepsAtReady[prio] = OsHleInternal::g_sleepTicksCalls.load(std::memory_order_relaxed);
            drawsAtReady[prio] = OsHleInternal::g_drawDoneCalls.load(std::memory_order_relaxed);
            continue;
        }
        if (over[prio] || now - readySince[prio] < threshold) {
            continue;
        }
        over[prio] = true;
        if (crossed[prio] >= 10) {
            continue;
        }
        ++crossed[prio];
        RT_LOGF(RT_TAG_OS, "runqueue: prio %u ready %lld ms without running (head 0x%08X); running 0x%08X, lr 0x%08X, "
                "chain:", prio, static_cast<long long>(threshold.count()),
                ::Memory::Read32(kThreadQueueArrayAddr + prio * 8u), ::Memory::Read32(kOSRunningContextAddr), cpu->lr);
        uint32_t frame = cpu->gpr[1];
        for (int depth = 0; depth < 20 && ::Memory::Contains(frame, 8); ++depth) {
            frame = ::Memory::Read32(frame);
            if (!::Memory::Contains(frame, 8)) {
                break;
            }
            std::fprintf(stderr, " %08X", ::Memory::Read32(frame + 4u));
        }
        std::fprintf(stderr, "; meanwhile %u OSSleepTicks, %u GXDrawDone\n",
                     OsHleInternal::g_sleepTicksCalls.load(std::memory_order_relaxed) - sleepsAtReady[prio],
                     OsHleInternal::g_drawDoneCalls.load(std::memory_order_relaxed) - drawsAtReady[prio]);
    }
}
