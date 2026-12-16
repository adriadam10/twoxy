// game_clock.cpp - the turbo speed's writer side (game_clock.h): TWOXY_SPEED (or Config.toml's [hacks] speed, the
// launcher's Hacks tab) at start and `ctl speed N`.
#include "game_clock.h"

#include "runtime_config.h"
#include "runtime_log.h"

#include <algorithm>
#include <cstdlib>
#include <mutex>

namespace GameClock {

namespace {
std::mutex g_writerMutex;
}

int SetSpeed(int speed) {
    speed = std::clamp(speed, 1, kMaxSpeed);
    std::lock_guard<std::mutex> lock(g_writerMutex);
    auto& a = detail::g_anchor;
    if (a.speed.load(std::memory_order_relaxed) == speed) {
        return speed;
    }
    const int64_t host = detail::HostNanos();
    const int64_t game = clock::now().time_since_epoch().count();
    a.seq.fetch_add(1, std::memory_order_acq_rel);
    a.host0.store(host, std::memory_order_relaxed);
    a.game0.store(game, std::memory_order_relaxed);
    a.speed.store(speed, std::memory_order_relaxed);
    a.seq.fetch_add(1, std::memory_order_release);
    RT_LOGF("turbo", "speed x%d\n", speed);
    return speed;
}

void InitFromEnvironment() {
    if (const char* value = std::getenv("TWOXY_SPEED")) {   // set, it wins: test runs keep their own
        if (*value) SetSpeed(static_cast<int>(std::strtol(value, nullptr, 10)));
    } else if (const int32_t speed = RuntimeConfigFile::HackSpeed(); speed > 1) {
        SetSpeed(speed);
    }
}

} // namespace GameClock
