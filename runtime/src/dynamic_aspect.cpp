// Viewport and VI aspect policy for the window: stretch, 16:9 or 4:3 kept, as Config.toml and the
// settings overlay ask. Wiicompiled also widened Mario Kart Wii's EGG::Screen canvas records here
// (dynamic aspect through the game's own screens); that part was Mario Kart Wii's engine and is gone.
#include "hle_stubs.h"

#include <atomic>
#include "aurora_events.h"

#include <dolphin/vi.h>

namespace {

bool g_widescreen = true;
bool g_forceAspect = false;
std::atomic_bool g_requestedForceAspect{false};
bool g_policyDirty = false;

} // namespace

void AssertMkwOffscreenScreenBypass() {}

void UpdateMkwDynamicAspectSurface(uint32_t surfaceWidth, uint32_t surfaceHeight) {
    const bool requestedForceAspect = g_requestedForceAspect.load(std::memory_order_acquire);
    if (g_forceAspect != requestedForceAspect) {
        g_forceAspect = requestedForceAspect;
        g_policyDirty = true;
    }
    if (surfaceWidth == 0 || surfaceHeight == 0 || !g_policyDirty) {
        return;
    }
    if (g_forceAspect && !g_widescreen) {
        AuroraSetViewportPolicy(AURORA_VIEWPORT_FIT);
        VILockAspectRatio(4, 3);
    } else {
        AuroraSetViewportPolicy(g_forceAspect ? AURORA_VIEWPORT_16_9 : AURORA_VIEWPORT_STRETCH);
        VIUnlockAspectRatio();
    }
    g_policyDirty = false;
}

void SetMkwForceAspect(bool enabled) {
    g_requestedForceAspect.store(enabled, std::memory_order_release);
}

void ConfigureMkwDynamicAspect(bool widescreen, bool forceAspect, uint32_t surfaceWidth, uint32_t surfaceHeight) {
    g_widescreen = widescreen;
    g_forceAspect = forceAspect;
    g_requestedForceAspect.store(forceAspect, std::memory_order_relaxed);
    g_policyDirty = true;
    g_dynamicAspectRatioEnabled = true;
    UpdateMkwDynamicAspectSurface(surfaceWidth, surfaceHeight);
}
