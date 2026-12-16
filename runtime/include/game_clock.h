// game_clock.h - the guest's clock: host time times the turbo speed, so a boot run goes N times faster.
//
// Everything that paces the game reads this clock instead of std::chrono::steady_clock: the VI retrace grid (vi.cpp),
// the time base the game reads with mftb and its alarms (ppc_helpers.cpp), OSSleepTicks' timers (os_sleep.cpp), the
// audio DMA cadence (audio.cpp) and the emulated Wii Remote's reports (wiimote_emu.cpp). With one of them left on the
// host clock the game would run some things fast and others not. Waits convert a game deadline to a host one with
// ToHost before they sleep.
//
// TWOXY_SPEED=N (1..16, default 1) at start, `ctl speed N` while running. A speed change keeps the clock's value and
// changes only its rate, so it never steps back. A seqlock, as in mkw-recomp's runtime/core/hacks/turbo.c (MIT, same
// author): the writer bumps seq to odd, changes the fields and bumps it to even; a reader retries while seq is odd or
// changed. While the speed was never changed (seq 0) the clock is the host's steady clock, exactly.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace GameClock {

namespace detail {
struct Anchor {
    std::atomic<uint32_t> seq{0};
    std::atomic<int64_t> host0{0};   // host nanoseconds at the last speed change
    std::atomic<int64_t> game0{0};   // game nanoseconds at that moment
    std::atomic<int64_t> speed{1};
};
inline Anchor g_anchor;

inline int64_t HostNanos() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Reads the three fields consistently and applies `f(host0, game0, speed)`.
template <typename F>
inline int64_t Read(F f) noexcept {
    for (;;) {
        const uint32_t s = g_anchor.seq.load(std::memory_order_acquire);
        const int64_t host0 = g_anchor.host0.load(std::memory_order_relaxed);
        const int64_t game0 = g_anchor.game0.load(std::memory_order_relaxed);
        const int64_t speed = g_anchor.speed.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (!(s & 1) && g_anchor.seq.load(std::memory_order_relaxed) == s) {
            return f(host0, game0, speed);
        }
    }
}
} // namespace detail

// A std::chrono clock on the game timeline, in nanoseconds; the same epoch as steady_clock until the first change.
struct clock {
    using rep = int64_t;
    using period = std::nano;
    using duration = std::chrono::nanoseconds;
    using time_point = std::chrono::time_point<clock>;
    static constexpr bool is_steady = true;

    static time_point now() noexcept {
        const int64_t host = detail::HostNanos();
        if (__builtin_expect(detail::g_anchor.seq.load(std::memory_order_acquire) == 0, 1)) {
            return time_point(duration(host));
        }
        return time_point(duration(detail::Read([host](int64_t host0, int64_t game0, int64_t speed) {
            // A host time read before the change maps to the change itself: no step back.
            return host >= host0 ? game0 + (host - host0) * speed : game0;
        })));
    }
};

using time_point = clock::time_point;

// The host moment at which the game clock reaches `t`, at the current speed: what a wait sleeps until.
inline std::chrono::steady_clock::time_point ToHost(time_point t) noexcept {
    const int64_t game = t.time_since_epoch().count();
    const int64_t host = detail::Read([game](int64_t host0, int64_t game0, int64_t speed) {
        return host0 + (game - game0) / speed;
    });
    return std::chrono::steady_clock::time_point(std::chrono::nanoseconds(host));
}

inline int Speed() noexcept { return static_cast<int>(detail::g_anchor.speed.load(std::memory_order_relaxed)); }

inline constexpr int kMaxSpeed = 16;

// Sets the speed (clamped to 1..kMaxSpeed) from now on and returns the one in force. One writer at a time.
int SetSpeed(int speed);

// Reads TWOXY_SPEED once, at start.
void InitFromEnvironment();

} // namespace GameClock
