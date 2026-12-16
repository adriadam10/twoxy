// Viewport and VI aspect policy for the window: stretch, 16:9 or 4:3 kept, as Config.toml and the
// settings overlay ask, and the ultrawide game ([video] aspect wider than 16:9). Wiicompiled also widened
// Mario Kart Wii's EGG::Screen canvas records here; that part was Mario Kart Wii's engine and is gone.
//
// Ultrawide, Hor+ (the design of mkw-recomp's ASPECT, runtime/core/boot/patches.c aspect_of, MIT, same author):
// SMG2 takes every aspect from MR::getScreenWidth, 812 units at 16:9 over the framebuffer's 456 lines. The
// camera's projection (CameraContext::updateProjectionMtx), CameraContext::getAspect and the 2D layouts all read
// it, so a wider screen shows more of the world at the sides and keeps the 2D, laid out about the centre,
// unstretched. "window" follows the window's shape; a fixed W:H keeps that shape with bars (Aurora's forced aspect).
#include "hle_stubs.h"
#include "hle/gx/gx_internal.h"
#include "guest_abi/dispatch.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include "aurora_events.h"
#include "runtime_config.h"
#include "runtime_log.h"

#include <dolphin/vi.h>

namespace {

bool g_widescreen = true;
bool g_forceAspect = false;
std::atomic_bool g_requestedForceAspect{false};
bool g_policyDirty = false;

constexpr float kAspect169 = 16.f / 9.f;
bool g_aspectWindow = false;               // [video] aspect = "window"
float g_aspectFixed = 0.f;                 // a W:H wider than 16:9, else 0
std::atomic<float> g_surfaceAspect{kAspect169};

// "W:H" wider than 16:9 by more than 0.01 (mkw-recomp's threshold), else 0.
float WiderThan169(float aspect) { return aspect > kAspect169 + 0.01f ? aspect : 0.f; }

void ParseAspectSetting(const std::string& setting) {
    g_aspectWindow = setting == "window";
    g_aspectFixed = 0.f;
    unsigned w = 0, h = 0;
    if (!g_aspectWindow && std::sscanf(setting.c_str(), "%u:%u", &w, &h) == 2 && w && h) {
        g_aspectFixed = WiderThan169(static_cast<float>(w) / static_cast<float>(h));
    }
}

// The game's aspect when it is wider than 16:9, else 0 (a 4:3 game never widens).
float WideAspect() {
    if (!g_widescreen) return 0.f;
    if (g_aspectWindow) return WiderThan169(g_surfaceAspect.load(std::memory_order_acquire));
    return g_aspectFixed;
}

} // namespace

// MR::getScreenWidth (0x80058560): 608 at 4:3, 812 at 16:9 (MR::isScreen16Per9, which SCGetAspectRatio decides),
// and 812 scaled to the ultrawide aspect, kept even so the 2D stays centred.
extern "C" uint32_t MR_getScreenWidth_Wide() {
    if (!g_widescreen) return 608;
    const float aspect = WideAspect();
    if (aspect <= 0.f) return 812;
    return 2u * static_cast<uint32_t>(std::lround(812.f * aspect / kAspect169 / 2.f));
}

PPC_NATIVE_OVERRIDE(80058560, MR_getScreenWidth_Wide, uint32_t, (), ());

// MR::setupDrawForNW4RLayout(scale) (0x80021640): the NW4R layouts' (menus, HUD) orthographic projection, which
// does not take getScreenWidth: 608 units wide (the layouts' own frame, 0x807D6E10) by the framebuffer's lines
// (the render mode's efbHeight, as MR::getScreenHeight reads it), each times 0.5 * scale, depth -1000..1000; then no
// culling and no Z. Wider than 16:9 its width grows by getScreenWidth() / 812, so the layouts keep their 16:9 shape in
// the middle instead of stretching across the screen. C_MTXOrtho's matrix as the SDK builds it.
extern "C" void MR_setupDrawForNW4RLayout_Wide(float scale) {
    const uint32_t r13 = GetPersistentCpuContext().gpr[13];
    const uint32_t renderMode = Memory::Read32(Memory::Read32(r13 - 4248) + 4);
    const float halfHeight = static_cast<float>(Memory::Read16(renderMode + 6)) * 0.5f * scale;
    const float widen = static_cast<float>(MR_getScreenWidth_Wide()) / (g_widescreen ? 812.f : 608.f);
    const float halfWidth = 608.f * 0.5f * scale * widen;
    const float t = halfHeight, b = -halfHeight, l = -halfWidth, r = halfWidth, n = -1000.f, f = 1000.f;
    std::array<float, 16> m{};
    m[0] = 2.f / (r - l);
    m[3] = -(r + l) / (r - l);
    m[5] = 2.f / (t - b);
    m[7] = -(t + b) / (t - b);
    m[10] = -1.f / (f - n);
    m[11] = -f / (f - n);
    m[15] = 1.f;
    GxHleSetProjection(m, GX_ORTHOGRAPHIC);
    GX__SetCullMode_8016f3b8(GX_CULL_NONE);
    GX__SetZMode_80172824(0, GX_NEVER, 0);
}

PPC_NATIVE_OVERRIDE_VOID(80021640, MR_setupDrawForNW4RLayout_Wide, (float scale), (scale));

void AssertMkwOffscreenScreenBypass() {}

void UpdateMkwDynamicAspectSurface(uint32_t surfaceWidth, uint32_t surfaceHeight) {
    const bool requestedForceAspect = g_requestedForceAspect.load(std::memory_order_acquire);
    if (g_forceAspect != requestedForceAspect) {
        g_forceAspect = requestedForceAspect;
        g_policyDirty = true;
    }
    if (surfaceWidth != 0 && surfaceHeight != 0) {
        g_surfaceAspect.store(static_cast<float>(surfaceWidth) / static_cast<float>(surfaceHeight),
                              std::memory_order_release);
    }
    if (surfaceWidth == 0 || surfaceHeight == 0 || !g_policyDirty) {
        return;
    }
    if (g_widescreen && g_aspectFixed > 0.f) {   // that shape, with bars on a window of another
        AuroraSetForcedAspect(g_aspectFixed);
        AuroraSetViewportPolicy(AURORA_VIEWPORT_16_9);
        VIUnlockAspectRatio();
    } else if (g_widescreen && g_aspectWindow) {   // the window's shape: the game widens with it
        AuroraSetViewportPolicy(AURORA_VIEWPORT_STRETCH);
        VIUnlockAspectRatio();
    } else if (g_forceAspect && !g_widescreen) {
        AuroraSetViewportPolicy(AURORA_VIEWPORT_FIT);
        VILockAspectRatio(4, 3);
    } else {
        AuroraSetForcedAspect(kAspect169);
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
    ParseAspectSetting(RuntimeConfigFile::VideoAspect());
    RT_LOG(RT_TAG_CONFIG) << "video.aspect=" << RuntimeConfigFile::VideoAspect()
                          << (g_aspectWindow ? " (the window's)" : "")
                          << (g_aspectFixed > 0.f ? " (ultrawide, bars to keep it)" : "") << std::endl;
    g_requestedForceAspect.store(forceAspect, std::memory_order_relaxed);
    g_policyDirty = true;
    g_dynamicAspectRatioEnabled = true;
    UpdateMkwDynamicAspectSurface(surfaceWidth, surfaceHeight);
}
