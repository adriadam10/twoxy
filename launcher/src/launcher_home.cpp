// The launcher's main page, laid out as mkw-recomp's start screen (runtime/ui/launcher/launcher.cpp page_main, MIT,
// Copyright (c) 2026 Adrià; the copy is in launcher.cpp here): the logo and the game's name, the blue Play, the row of
// connected controllers (it opens the Controls tab), the menu rows with their accent band, Quit; at the bottom the
// status line, the GitHub mark and that no game data comes with it. Each element comes in with the intro
// (launcher_logo.h) and a controller moves a cursor over the rows (ImGui's gamepad navigation, SDL's gamepads).
#include "launcher_home.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>

#include "imgui_internal.h"   // ImGui::RenderTextEllipsis
#include "launcher_brand.h"
#include "launcher_logo.h"
#include "launcher_look.h"
#include "ui_text.h"

#ifndef TWOXY_LAUNCHER_COMMIT
#define TWOXY_LAUNCHER_COMMIT "dev"
#endif

namespace {

const HomeView *V;   // the frame's view, for the helpers below

ImVec4 col4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

ImU32 mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = col4(a), y = col4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t,
                                                 x.w + (y.w - x.w) * t));
}

ImU32 with_alpha(ImU32 c, int a) { return (c & ~IM_COL32_A_MASK) | ((ImU32)a << IM_COL32_A_SHIFT); }

// 0..1 following on (the cursor over a button) with an exponential ease-out, kept per id in the window's storage.
// During a shot the end value at once: a frame taken on the way would differ from run to run.
float eased(ImGuiID id, bool on) {
    float *v = ImGui::GetStateStorage()->GetFloatRef(id, 0);
    float to = on ? 1.0f : 0.0f;
    *v = V->shot ? to : *v + (to - *v) * (1 - expf(-16 * ImGui::GetIO().DeltaTime));
    return *v;
}

float intro(int i) { return launcher_intro(V->shot ? 0 : V->intro_t0, i); }
void intro_apply(ImDrawList *dl, int start, float k) { launcher_intro_apply(dl, start, k, V->scale); }

// A drawn button: an invisible button with the hand cursor, how far its hover has eased in (mouse or the controller's
// cursor), and whether the controller's cursor is on it.
struct Hot {
    bool hit, held, cursor;
    float t;
};

Hot hot_button(const char *id, ImVec2 size, bool enabled = true) {
    ImGui::BeginDisabled(!enabled);
    Hot h;
    // ImGui leaves an InvisibleButton out of navigation unless asked (ImGuiButtonFlags_EnableNav); its own cursor is
    // hidden: each button draws its own (focus_ring, or the menu row's band).
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));
    h.hit = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    ImGui::PopStyleColor();
    bool over = ImGui::IsItemHovered();
    if (enabled && over) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    h.held = ImGui::IsItemActive();
    h.cursor = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
    h.t = eased(ImGui::GetItemID(), enabled && (over || h.cursor));
    ImGui::EndDisabled();
    return h;
}

// Text on one line from pos to max_x in col, cut with an ellipsis when it does not fit (a long name).
void text_fit(ImDrawList *dl, ImVec2 pos, float max_x, ImU32 col, const char *text) {
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::RenderTextEllipsis(dl, pos, ImVec2(max_x, pos.y + ImGui::GetTextLineHeight()), max_x, max_x, text, nullptr,
                              nullptr);
    ImGui::PopStyleColor();
}

// The controller's cursor around a drawn button, a little outside it.
void focus_ring(ImVec2 a, ImVec2 b) {
    float s = V->scale;
    ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x - 4 * s, a.y - 4 * s), ImVec2(b.x + 4 * s, b.y + 4 * s), LOOK_FOCUS,
                                        6 * s, 0, 2 * s);
}

// The page's one blue button: a play triangle and the label on the left, in the heading's size.
bool play_button(const char *label, ImVec2 size, bool enabled) {
    float s = V->scale;
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + size.x, a.y + size.y);
    Hot h = hot_button("##play", size, enabled);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 fill = !enabled ? LOOK_RAISED : h.held ? LOOK_ACCENT_DOWN : mix(LOOK_ACCENT, LOOK_ACCENT_HOT, h.t);
    ImU32 text = enabled ? IM_COL32(255, 255, 255, 255) : LOOK_OFF;
    dl->AddRectFilled(a, b, fill, 4 * s);
    if (h.cursor) focus_ring(a, b);
    float fs = V->head->FontSize, k = fs * 0.32f, gap = 18 * s;
    float x = a.x + 28 * s, cy = (a.y + b.y) * 0.5f;   // on the left, in line with the menu's labels
    dl->AddTriangleFilled(ImVec2(x, cy - k), ImVec2(x + k * 1.6f, cy), ImVec2(x, cy + k), text);
    dl->AddText(V->head, fs, ImVec2(x + k * 1.6f + gap, cy - fs * 0.5f), text, label);
    return h.hit;
}

// Under Play, whether a controller is there before the game starts: the first gamepad's name (and how many more), or
// that none is; it opens the Controls tab. SDL's gamepads (SDL_INIT_GAMEPAD), the ones the game will see.
bool pad_row(float w, float hgt) {
    float s = V->scale, lh = ImGui::GetTextLineHeight();
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + hgt);
    Hot h = hot_button("##pads", ImVec2(w, hgt));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, mix(with_alpha(LOOK_ROW, 0), LOOK_ROW_HOT, h.t), 4 * s);
    dl->AddRect(a, b, LOOK_LINE, 4 * s, 0, s);
    if (h.cursor) focus_ring(a, b);
    int pads = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&pads);
    char text[200];
    if (pads > 0) {
        const char *name = SDL_GetGamepadNameForID(ids[0]);
        int n = snprintf(text, sizeof text, menu_text(UI_LAUNCH_PAD), name ? name : "?");
        if (pads > 1 && n > 0 && n < (int)sizeof text) snprintf(text + n, sizeof text - n, " +%d", pads - 1);
        if (ImGui::IsItemHovered() && pads > 1) {
            ImGui::BeginTooltip();
            for (int i = 0; i < pads; i++) ImGui::TextUnformatted(SDL_GetGamepadNameForID(ids[i]));
            ImGui::EndTooltip();
        }
    } else {
        snprintf(text, sizeof text, "%s", menu_text(UI_LAUNCH_PAD_NONE));
    }
    SDL_free(ids);
    const char *go = menu_text(UI_LAUNCH_CONFIGURE);
    float cy = (a.y + b.y) * 0.5f, ty = cy - lh * 0.5f, gw = ImGui::CalcTextSize(go).x, x = a.x + 14 * s;
    dl->AddCircleFilled(ImVec2(x + 4 * s, cy), 4 * s, pads > 0 ? LOOK_OK : LOOK_DIM, 12);
    text_fit(dl, ImVec2(x + 18 * s, ty), b.x - gw - 28 * s, mix(LOOK_HEADING, LOOK_TEXT, h.t), text);
    dl->AddText(ImVec2(b.x - 14 * s - gw, ty), mix(LOOK_ACCENT_HOT, LOOK_TEXT, h.t), go);
    return h.hit;
}

// The height of a menu row: 60 at 1080 lines, never under 44 pixels (the smallest target a hurried mouse hits).
float item_height() { return fmaxf(44.0f, 60 * V->scale); }

// A menu row: the label alone at rest; under the mouse or the controller's cursor a band of the accent that fades
// out to the right comes in under it, with a bar at its left edge.
bool menu_item(const char *label, float width) {
    float s = V->scale, hgt = item_height();
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + hgt);
    ImGui::PushID(label);
    Hot h = hot_button("##item", ImVec2(width, hgt));
    ImGui::PopID();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (h.t > 0.01f) {
        ImU32 c = h.held ? LOOK_ACCENT_DOWN : LOOK_ACCENT;
        ImU32 from = with_alpha(c, (int)(217 * h.t)), to = with_alpha(c, 0);
        dl->AddRectFilledMultiColor(a, b, from, to, to, from);
        dl->AddRectFilled(a, ImVec2(a.x + 3 * s, b.y), with_alpha(IM_COL32_WHITE, (int)(255 * h.t)));
    }
    float fs = V->item->FontSize;
    dl->AddText(V->item, fs, ImVec2(a.x + 24 * s + 4 * s * h.t, (a.y + b.y - fs) * 0.5f),
                mix(LOOK_HEADING, LOOK_TEXT, h.t), label);
    return h.hit;
}

}   // namespace

HomeAction home_page(float w, float h, const HomeView &v) {
    V = &v;
    HomeAction act = HOME_NONE;
    float s = v.scale, left = 96 * s, cw = 440 * s, edge = 56 * s, lh = ImGui::GetTextLineHeight();
    float mark = 84 * s, items = item_height(), gap = 12 * s;
    float play_h = fmaxf(52.0f, 76 * s), pad_h = fmaxf(36.0f, 48 * s);
    float col_h = mark + 48 * s + play_h + gap + pad_h + gap + items * 2 + 28 * s + items;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, gap));
    ImGui::Begin("##main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                        ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p(left, fmaxf(40 * s, (h - col_h) * 0.45f));
    ImGui::SetCursorScreenPos(p);
    ImGui::BeginGroup();
    int v0 = dl->VtxBuffer.Size;
    launcher_logo(dl, p, mark);
    float ts = v.big->FontSize, tx = p.x + mark + 24 * s, by = p.y + (mark - ts) * 0.5f;
    dl->AddText(v.big, ts, ImVec2(tx, by - ts * 0.06f), LOOK_TEXT, menu_text(UI_LAUNCH_TITLE));
    intro_apply(dl, v0, intro(0));
    ImGui::Dummy(ImVec2(cw, mark + 48 * s - gap));
    static bool focused = false;   // the controller's cursor starts on Play
    if (!focused) {
        ImGui::SetKeyboardFocusHere();
        focused = true;
    }
    v0 = dl->VtxBuffer.Size;
    if (play_button(menu_text(UI_LAUNCH_PLAY), ImVec2(cw, play_h), v.game_found)) act = HOME_PLAY;
    intro_apply(dl, v0, intro(1));
    v0 = dl->VtxBuffer.Size;
    if (pad_row(cw, pad_h)) act = HOME_CONTROLS;
    intro_apply(dl, v0, intro(2));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    v0 = dl->VtxBuffer.Size;
    if (menu_item(menu_text(UI_LAUNCH_SETTINGS), cw)) act = HOME_SETTINGS;
    intro_apply(dl, v0, intro(3));
    v0 = dl->VtxBuffer.Size;
    if (menu_item(menu_text(UI_LAUNCH_MODS), cw)) act = HOME_MODS;
    intro_apply(dl, v0, intro(4));
    ImGui::Dummy(ImVec2(0, 28 * s));
    v0 = dl->VtxBuffer.Size;
    if (menu_item(menu_text(UI_LAUNCH_QUIT), cw)) act = HOME_QUIT;
    intro_apply(dl, v0, intro(5));
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    // the status line at the lower left: the game missing, no graphics card for it, or how the last game ended
    v0 = dl->VtxBuffer.Size;
    const bool gpu = v.game_found && v.gpu_warn;
    const char *status = !v.game_found ? menu_text(UI_LAUNCH_NO_GAME) : gpu ? v.gpu_warn : v.note[0] ? v.note : nullptr;
    if (status) {
        ImU32 c = !v.game_found || gpu ? LOOK_WARN : LOOK_BAD;
        if (gpu) {   // the warning wrapped, ending on the status line, and what to install above it
            const float ww = w * 0.55f;
            const float sh = ImGui::CalcTextSize(status, nullptr, false, ww).y;
            const float top = h - 48 * s - sh;
            dl->AddText(nullptr, 0.0f, ImVec2(left, top), c, status, nullptr, ww);
            if (v.gpu_help) {
                const float hh = ImGui::CalcTextSize(v.gpu_help, nullptr, false, ww).y;
                dl->AddText(nullptr, 0.0f, ImVec2(left, top - 8 * s - hh), LOOK_DIM, v.gpu_help, nullptr, ww);
            }
        } else {
            text_fit(dl, ImVec2(left, h - 48 * s - lh), w * 0.55f, c, status);
        }
        if (v.game_found && !gpu && v.note_log) {   // the stopped game's log, one click away
            const float tw = std::min(ImGui::CalcTextSize(status).x, w * 0.55f);
            ImGui::SetCursorScreenPos(ImVec2(left + tw + 16 * s, h - 48 * s - lh - 2 * s));
            if (ImGui::SmallButton(menu_text(UI_ADV_OPEN_LOGS))) act = HOME_OPEN_LOG;
            ImGui::SameLine();
            if (ImGui::SmallButton(menu_text(UI_LAUNCH_LASTRUN_DISMISS))) act = HOME_DISMISS;
        }
    }
    // the project's GitHub page above the version, as its mark (a brand name: nothing to translate)
    {
        float is = roundf(34 * s);
        ImVec2 a(w - edge - is, h - 48 * s - lh - 2 * (lh + 6 * s) - (is - lh) - 8 * s), b(a.x + is, a.y + is);
        ImGui::SetCursorScreenPos(a);
        Hot g = hot_button("##github", ImVec2(is, is));
        if (g.cursor) focus_ring(a, b);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("GitHub");
        ImTextureID t = launcher_brand_icon(v.ren, BRAND_GITHUB, (int)is);
        if (t) dl->AddImage(t, a, b, ImVec2(0, 0), ImVec2(1, 1), mix(LOOK_HEADING, LOOK_TEXT, g.t));
        else dl->AddText(a, mix(LOOK_HEADING, LOOK_TEXT, g.t), "GitHub");
        if (g.hit) SDL_OpenURL("https://github.com/adriadam10/twoxy");
    }
    intro_apply(dl, v0, intro(6));
    ImGui::End();
    ImGui::PopStyleVar(2);

    // at the lower right: that no game data comes with it and the build, over the keys
    ImDrawList *fg = ImGui::GetForegroundDrawList();
    int f0 = fg->VtxBuffer.Size;
    char foot[200];
    snprintf(foot, sizeof foot, "%s · twoxy %s", menu_text(UI_LAUNCH_NO_GAME_DATA), TWOXY_LAUNCHER_COMMIT);
    const char *keys = menu_text(UI_LAUNCH_KEYS);
    float right = w - edge, y = h - 48 * s - lh;
    fg->AddText(ImVec2(right - ImGui::CalcTextSize(keys).x, y), LOOK_DIM, keys);
    fg->AddText(ImVec2(right - ImGui::CalcTextSize(foot).x, y - lh - 6 * s), LOOK_DIM, foot);
    intro_apply(fg, f0, intro(6));
    return act;
}
