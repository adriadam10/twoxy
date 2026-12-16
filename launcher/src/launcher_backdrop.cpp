// The start screen's background (launcher_backdrop.h): a flat dark window, with the player's splash.png as the main
// page's picture when there is one. Split from launcher.cpp, which keeps the pages.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "imgui.h"
#include "launcher_backdrop.h"
#include "launcher_logo.h"
#include "launcher_look.h"
#include "shim/launcher_plat.h"

static SDL_Texture *g_splash;   // splash.png next to the executable, the player's own picture
static int g_splash_w, g_splash_h;

void backdrop_load(SDL_Renderer *ren, const char *exe_dir) {
    char path[1100];
    snprintf(path, sizeof path, "%s/splash.png", exe_dir);
    if (!plat_file_exists(path)) return;
    SDL_Surface *s = SDL_LoadPNG(path);
    if (!s) return;
    g_splash = SDL_CreateTextureFromSurface(ren, s);
    g_splash_w = s->w, g_splash_h = s->h;
    SDL_DestroySurface(s);
}

void backdrop_free(void) {
    if (g_splash) SDL_DestroyTexture(g_splash);
    g_splash = nullptr;
}

bool backdrop_has_picture(void) { return g_splash != nullptr; }

// The logo (docs/images/logo.svg) as the main page's picture: a night sky of small stars, and the logo's star large,
// past the window's right edge, in the dark tones of the page, its orbit turning slowly around it (the back half
// behind the star, the front half over it). Only the shape of the port's own logo: no art of the game.
static void sky(ImDrawList *dl, float w, float h) {
    // The orbit's phase goes on only while the window has the focus: in the background the picture holds still (no
    // motion the player is not looking at, and no work for it). A shot: the same picture every run.
    // (test) TWOXY_LAUNCHER_SHOT_INTRO=1: a shot during the intro, which then plays as without a shot
    static const bool still = getenv("TWOXY_LAUNCHER_SHOT") != nullptr && !getenv("TWOXY_LAUNCHER_SHOT_INTRO");
    static float phase = 0.8f;
    if (!still && !ImGui::GetIO().AppFocusLost) phase += ImGui::GetIO().DeltaTime * 0.25f;
    // the small stars: the same places every run (a fixed sequence), twinkling with the phase
    uint32_t seed = 0x2A5F17u;
    auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
    for (int i = 0; i < 90; i++) {
        float x = w * (0.30f + 0.70f * rnd()), y = h * rnd(), r = (0.6f + 1.6f * rnd()) * h / 1080.0f * 2.0f;
        float a = 0.35f + 0.35f * sinf(phase * 3.0f + i * 1.7f);
        dl->AddCircleFilled(ImVec2(x, y), r, ImGui::ColorConvertFloat4ToU32(ImVec4(0.62f, 0.86f, 1.0f, a * 0.55f)));
    }
    // the star and its orbit, as in the logo: centre, size and the orbit's tilt. They come in when the page is first
    // shown: in 0.9 s, fading in and sliding from the right (launcher_ease_out); a shot, already in.
    static double t0 = 0;
    if (t0 <= 0) t0 = ImGui::GetTime();
    const float k = still ? 1.0f : launcher_ease_out(fminf(1.0f, (float)(ImGui::GetTime() - t0) / 0.9f));
    const int v0 = dl->VtxBuffer.Size;
    ImVec2 c(w * 0.80f, h * 0.50f);
    float R = h * 0.42f, tilt = -0.21f;
    ImVec2 pts[10];
    for (int i = 0; i < 10; i++) {
        float a = -1.5707963f + i * 0.6283185f, r = i % 2 ? R * 0.52f : R;
        pts[i] = ImVec2(c.x + r * cosf(a), c.y + r * sinf(a));
    }
    const ImU32 orbit = IM_COL32(44, 58, 84, 255), body = IM_COL32(30, 36, 50, 255);
    ImVec2 ec(c.x, c.y + R * 0.30f), er(R * 1.50f, R * 0.36f);
    // the orbit as two half ellipses (back, then the star, then front); a bright dot runs along it
    auto ring = [&](float a0, float a1, float thick, ImU32 col) {
        const int n = 48;
        ImVec2 p[n + 1];
        for (int i = 0; i <= n; i++) {
            float a = a0 + (a1 - a0) * i / n, x = er.x * cosf(a), y = er.y * sinf(a);
            p[i] = ImVec2(ec.x + x * cosf(tilt) - y * sinf(tilt), ec.y + x * sinf(tilt) + y * cosf(tilt));
        }
        dl->AddPolyline(p, n + 1, col, ImDrawFlags_None, thick);
    };
    const float thick = h * 0.022f, pi = 3.14159265f;
    ring(pi, 2 * pi, thick, orbit);   // the back half: y < 0 before the tilt, above the centre
    dl->AddConcavePolyFilled(pts, 10, body);
    ring(0, pi, thick + h * 0.03f, LOOK_BG);   // the gap of the page's colour around the front half
    ring(0, pi, thick, orbit);
    float a = fmodf(phase, 2 * pi), x = er.x * cosf(a), y = er.y * sinf(a);
    if (sinf(a) > 0 || fabsf(x) > R * 0.6f)   // the dot hides behind the star
        dl->AddCircleFilled(ImVec2(ec.x + x * cosf(tilt) - y * sinf(tilt), ec.y + x * sinf(tilt) + y * cosf(tilt)),
                            thick * 0.9f, IM_COL32(159, 220, 255, 160));
    if (k < 1.0f) {
        for (int i = v0; i < dl->VtxBuffer.Size; i++) {
            ImDrawVert &vx = dl->VtxBuffer[i];
            vx.pos.x += (1.0f - k) * h * 0.12f;
            const ImU32 alpha = (vx.col >> IM_COL32_A_SHIFT) & 0xFF;
            vx.col = (vx.col & ~IM_COL32_A_MASK) | ((ImU32)(alpha * k) << IM_COL32_A_SHIFT);
        }
    }
    // the left of the window back to the page's colour, under the menu, through a long fade
    ImU32 bg = LOOK_BG, none = IM_COL32(18, 21, 27, 0);
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(w * 0.30f, h), bg);
    dl->AddRectFilledMultiColor(ImVec2(w * 0.30f - 1, 0), ImVec2(w * 0.58f, h), bg, none, none, bg);
}

// ---- the background: the window's flat colour (no art of the game ships with the port). picture (the main page): the
// player's splash.png over the whole window, darkened on the left under the menu; without one, the logo's sky.
void backdrop_draw(ImDrawList *dl, float w, float h, bool picture) {
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), LOOK_BG);
    if (!picture) return;
    if (!g_splash) {
        sky(dl, w, h);
        return;
    }
    float k = fmaxf(w / g_splash_w, h / g_splash_h), sw = g_splash_w * k, sh = g_splash_h * k;
    dl->AddImage((ImTextureID)(intptr_t)g_splash, ImVec2((w - sw) / 2, (h - sh) / 2), ImVec2((w + sw) / 2, (h + sh) / 2));
    ImU32 dark = IM_COL32(18, 21, 27, 235), none = IM_COL32(18, 21, 27, 0);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w * 0.62f, h), dark, none, none, dark);
    dl->AddRectFilledMultiColor(ImVec2(0, h * 0.75f), ImVec2(w, h), none, none, dark, dark);
}
