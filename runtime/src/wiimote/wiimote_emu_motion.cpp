// wiimote_emu_motion.cpp - the emulated Remote's accelerometer: at rest, gravity alone; while Shake is held, the
// back-and-forth movement Dolphin simulates for its Shake group, whose acceleration is what the game reads as a spin.
// Ported from Dolphin's Dynamics.cpp (EmulateShake, ApproachPositionWithJerk, CalculateStopDistance and
// ConvertAccelData) and the Shake group's defaults in ControlGroup/Force.cpp (10 cm of travel, 6 shakes a second, the
// three axes on the same input as Dolphin binds them), GPL-2.0-or-later, commit a33da04.
#include "wiimote_emu_remote.h"

#include <algorithm>
#include <cmath>

namespace WiimoteEmu::detail {
namespace {

constexpr double kGravity = 9.80665;          // MathUtil.h GRAVITY_ACCELERATION
constexpr double kShakeIntensity = 0.10;      // Shake::GetIntensity: the 10 cm default, in metres
constexpr double kShakeFrequency = 6;         // Shake::GetFrequency default, Hz
constexpr double kStep = 1.0 / 200;           // a data report every 5 ms (::Wiimote::UPDATE_FREQ)

double Sign(double v) { return (0 < v) - (v < 0); }

double StopDistance(double velocity, double acceleration, double maxJerk) {
    const double flip = velocity < 0 ? -1 : 1;
    const double v0 = velocity * flip;
    const double a0 = acceleration * flip;
    const double j = maxJerk;
    const double t0 = a0 / j;
    const double d0 = std::pow(a0, 3) / (3 * j * j) + (a0 * v0) / j;
    const double v1 = v0 + a0 * std::abs(t0) - std::copysign(j * t0 * t0 / 2, t0);
    const double d1 = std::copysign(std::pow(std::abs(v1), 3.0 / 2), v1) / std::sqrt(j);
    return (d0 + d1) * flip;
}

} // namespace

void Motion::Step(bool shaking) {
    if (!shaking && position == Vec3{} && velocity == Vec3{} && acceleration == Vec3{}) return;
    Vec3 target{};
    if (shaking) target.fill(kShakeIntensity / 2);
    for (size_t i = 0; i < 3; ++i) {
        if (target[i] != 0 &&
            (velocity[i] * std::copysign(1.0, target[i]) < 0 || position[i] / target[i] > 0.5)) {
            target[i] *= -1;
        }
    }
    const double travelTime = 1 / kShakeFrequency / 2;   // from the top of one shake to the bottom
    for (size_t i = 0; i < 3; ++i) {
        const double halfDistance = std::max(std::abs(target[i]), std::abs(position[i]));
        const double maxJerk = halfDistance / std::pow(travelTime / 2, 3);
        if (maxJerk == 0) {
            position[i] = velocity[i] = acceleration[i] = 0;
            continue;
        }
        // ApproachPositionWithJerk, one axis at a time.
        const double offset = target[i] - position[i];
        const double jerk = Sign(offset - StopDistance(velocity[i], acceleration[i], maxJerk)) * maxJerk;
        acceleration[i] += jerk * kStep;
        velocity[i] += acceleration[i] * kStep + jerk * kStep * kStep / 2;
        const double change =
            velocity[i] * kStep + acceleration[i] * kStep * kStep / 2 + jerk * kStep * kStep * kStep / 6;
        if (change / offset > 1.0) {   // it would overshoot: assume it stopped right on target
            acceleration[i] = velocity[i] = 0;
            position[i] = target[i];
        } else {
            position[i] += change;
        }
    }
}

// ConvertAccelData: gravity on +Z with the Remote pointing at the screen, plus the shake, as 10-bit counts.
std::array<uint16_t, 3> Motion::Accel() const {
    constexpr double zero = kAccelZeroG << 2, one = kAccelOneG << 2;
    const Vec3 total = {acceleration[0], acceleration[1], acceleration[2] + kGravity};
    std::array<uint16_t, 3> out{};
    for (size_t i = 0; i < 3; ++i) {
        out[i] = static_cast<uint16_t>(std::clamp(std::lround(total[i] * (one - zero) / kGravity + zero), 0L, 1023L));
    }
    return out;
}

} // namespace WiimoteEmu::detail
