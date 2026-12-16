// The start screen's logo and motion (launcher_logo.h), split from launcher.cpp, which keeps the pages.
#include <math.h>

#include "launcher_logo.h"

#include "launcher_brand.h"

static SDL_Renderer *g_ren;

void launcher_logo_renderer(SDL_Renderer *ren) { g_ren = ren; }

// docs/images/logo.svg rasterised at the size it is drawn (launcher_brand), so it stays sharp at any scale.
void launcher_logo(ImDrawList *dl, ImVec2 p, float size) {
    ImTextureID tex = launcher_brand_icon(g_ren, BRAND_LOGO, (int)ceilf(size));
    if (tex) dl->AddImage(tex, p, ImVec2(p.x + size, p.y + size));
}

float launcher_ease_out(float p) {
    p = fminf(1.0f, fmaxf(0.0f, p));
    return 1 - (1 - p) * (1 - p) * (1 - p);
}

// As Dusklight's start screen does: the elements come in one after the other.
float launcher_intro(double t0, int i) {
    if (t0 <= 0) return 1;
    return launcher_ease_out((float)((ImGui::GetTime() - t0 - 0.08 * i) / 0.35));
}

// One call fades whatever an element drew, its shapes and its text alike. The hit box stays put.
void launcher_intro_apply(ImDrawList *dl, int start, float k, float scale) {
    if (k >= 1) return;
    float dy = (1 - k) * 12 * scale;
    for (int i = start; i < dl->VtxBuffer.Size; i++) {
        ImDrawVert &v = dl->VtxBuffer[i];
        v.pos.y += dy;
        ImU32 a = (v.col >> IM_COL32_A_SHIFT) & 0xFF;
        v.col = (v.col & ~IM_COL32_A_MASK) | ((ImU32)(a * k) << IM_COL32_A_SHIFT);
    }
}

bool launcher_fade(ImDrawList *dl, float w, float h, ImU32 c, double t0, float secs) {
    float k = launcher_ease_out((float)((ImGui::GetTime() - t0) / secs));
    if (k >= 1) return false;
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), (c & ~IM_COL32_A_MASK) | ((ImU32)(255 * (1 - k)) << IM_COL32_A_SHIFT));
    return true;
}
