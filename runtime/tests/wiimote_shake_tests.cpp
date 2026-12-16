// The emulated Remote's simulated shake (src/wiimote/wiimote_emu_motion.cpp): at rest the accelerometer reads
// gravity alone; held, it swings well past one g both ways, as a hand shaking the Remote; let go, it settles back to
// rest. What the game takes for a spin is that swing, so a shake that stays at rest would be a silent failure.
#include "wiimote_emu_remote.h"

#include <cstdio>
#include <cstdlib>

using WiimoteEmu::detail::kAccelOneG;
using WiimoteEmu::detail::kAccelZeroG;
using WiimoteEmu::detail::Motion;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("  FAIL: %s\n", what);
        ++g_failures;
    }
}

}   // namespace

int main() {
    constexpr int zero = kAccelZeroG << 2, oneG = (kAccelOneG - kAccelZeroG) << 2;
    Motion motion;
    auto a = motion.Accel();
    Check(a[0] == zero && a[1] == zero && a[2] == zero + oneG, "at rest: gravity on +Z only");

    int low = zero, high = zero, crossings = 0, last = 0;
    for (int report = 0; report < 200; ++report) {   // one second of reports at 200 Hz
        motion.Step(true);
        a = motion.Accel();
        low = std::min<int>(low, a[0]);
        high = std::max<int>(high, a[0]);
        const int side = a[0] > zero + oneG / 2 ? 1 : a[0] < zero - oneG / 2 ? -1 : 0;
        if (side != 0 && side != last) ++crossings, last = side;
    }
    std::printf("shake: X from %d to %d counts (rest %d, one g %d), %d swings in 1 s\n", low, high, zero, oneG,
                crossings);
    Check(high - zero > oneG && zero - low > oneG, "held: X swings past one g both ways");
    Check(crossings >= 6, "held: several swings a second (Dolphin's 6 Hz)");

    for (int report = 0; report < 200; ++report) motion.Step(false);
    a = motion.Accel();
    Check(a[0] == zero && a[1] == zero && a[2] == zero + oneG, "let go: back to rest within a second");

    std::printf(g_failures ? "%d failures\n" : "ok\n", g_failures);
    return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
