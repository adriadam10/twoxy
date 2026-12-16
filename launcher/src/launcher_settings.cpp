// The Settings page (launcher_settings.h): the game's Config.toml in three tabs, each row written to the file as soon
// as it changes (launcher_cfg). A key the file does not have shows the default the game itself uses for it
// (runtime_config.h's accessors and main.cpp), so what the page says is what the game will do.
#include "launcher_settings.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <string>

#include "launcher_cfg.h"
#include "launcher_keys.h"
#include "launcher_pad.h"
#include "launcher_look.h"
#include "ui_language.h"
#include "ui_text.h"

namespace {

int g_want_tab = -1;   // the tab to select at the next draw (settings_select_tab), -1 none

float g_scale = 1;

ImVec4 col4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// A row: its label on the left, its control on the right half; true: the control goes next, on the same line.
void label(const char *text, const char *note = nullptr) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    if (note && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", note);
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x * 0.45f);
    ImGui::SetNextItemWidth(ImGui::GetWindowContentRegionMax().x * 0.5f);
}

void toggle(const char *text, const char *section, const char *key, bool value, const char *note = nullptr) {
    label(text, note);
    ImGui::PushID(key);
    bool v = value;
    if (ImGui::Checkbox("##v", &v)) cfg_write(section, key, v ? "true" : "false");
    ImGui::PopID();
}

struct Option {
    const char *name;   // a name that is not translated (numbers), or nullptr: text's
    std::string toml;   // the value as TOML
    UiTextId text = UI_TEXT_COUNT;
    const char *shown() const { return name ? name : menu_text(text); }
};

// A choice among options; current: the index shown (-1: a value outside them, shown as other).
void choice(const char *text, const char *section, const char *key, const Option *options, int count, int current,
            const char *other = nullptr, const char *note = nullptr) {
    label(text, note);
    ImGui::PushID(key);
    const char *shown = current >= 0 ? options[current].shown() : (other ? other : "?");
    if (ImGui::BeginCombo("##v", shown)) {
        for (int i = 0; i < count; i++)
            if (ImGui::Selectable(options[i].shown(), i == current)) cfg_write(section, key, options[i].toml);
        ImGui::EndCombo();
    }
    ImGui::PopID();
}

// A 0..1 volume as a percentage; written when the slider is let go, not on every step of a drag.
void volume(const char *text, const char *key, float value) {
    label(text);
    ImGui::PushID(key);
    float *drag = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("drag"), value);
    int pct = (int)(*drag * 100 + 0.5f);
    if (ImGui::SliderInt("##v", &pct, 0, 100, "%d %%")) *drag = pct / 100.0f;
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        char v[16];
        snprintf(v, sizeof v, "%.2f", *drag);
        cfg_write("audio", key, v);
    }
    if (!ImGui::IsItemActive()) *drag = value;   // follows the file when not dragged
    ImGui::PopID();
}

void int_slider(const char *text, const char *section, const char *key, int value, int lo, int hi, const char *fmt,
                const char *note = nullptr) {
    label(text, note);
    ImGui::PushID(key);
    int *drag = ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("drag"), value);
    ImGui::SliderInt("##v", drag, lo, hi, fmt);
    if (ImGui::IsItemDeactivatedAfterEdit()) cfg_write(section, key, std::to_string(*drag));
    if (!ImGui::IsItemActive()) *drag = value;
    ImGui::PopID();
}

void heading(const char *text) {
    ImGui::Dummy(ImVec2(0, 10 * g_scale));
    ImGui::TextColored(col4(LOOK_HEADING), "%s", text);
    ImGui::Separator();
}

void tab_screen(const RuntimeUserConfig &c) {
    heading(menu_text(UI_SET_WINDOW));
    static const Option kMode[] = {{nullptr, "\"windowed\"", UI_SET_MODE_WINDOW},
                                   {nullptr, "\"borderless\"", UI_SET_MODE_BORDERLESS},
                                   {nullptr, "\"exclusive\"", UI_SET_MODE_FULLSCREEN}};
    const std::string mode = c.displayMode.value_or("windowed");
    int m = mode == "borderless" ? 1 : mode == "exclusive" ? 2 : 0;
    choice(menu_text(UI_SET_DISPLAY_MODE), "video", "display_mode", kMode, 3, m);

    const bool wide = c.widescreen.value_or(true);   // the game's default (main.cpp, hle/sc.cpp)
    const unsigned ww = c.windowWidth.value_or(wide ? 854 : 640), wh = c.windowHeight.value_or(wide ? 480 : 528);
    static const unsigned kSizes[][2] = {{854, 480}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}};
    char other[32];
    snprintf(other, sizeof other, "%u x %u", ww, wh);
    label(menu_text(UI_SET_WINDOW_SIZE), menu_text(UI_SET_WINDOW_SIZE_DESC));
    if (ImGui::BeginCombo("##size", other)) {
        for (auto &s : kSizes) {
            char name[32];
            snprintf(name, sizeof name, "%u x %u", s[0], s[1]);
            if (ImGui::Selectable(name, s[0] == ww && s[1] == wh)) {
                cfg_write("video", "window_width", std::to_string(s[0]));
                cfg_write("video", "window_height", std::to_string(s[1]));
            }
        }
        ImGui::EndCombo();
    }

    heading(menu_text(UI_SET_PICTURE));
    static const Option kWide[] = {{"4:3", "false"}, {"16:9", "true"}};
    choice(menu_text(UI_SET_ASPECT), "video", "widescreen", kWide, 2, wide ? 1 : 0, nullptr,
           menu_text(UI_SET_ASPECT_DESC));
    if (wide) {   // wider than 16:9 (runtime/src/dynamic_aspect.cpp), mkw-recomp's values
        static const Option kUltra[] = {{"16:9", "\"16:9\""}, {nullptr, "\"window\"", UI_SET_ULTRAWIDE_WINDOW},
                                        {"21:9", "\"21:9\""}, {"32:9", "\"32:9\""}, {"48:9", "\"48:9\""}};
        static const char *const kUltraValue[] = {"16:9", "window", "21:9", "32:9", "48:9"};
        const std::string aspect = c.aspect.value_or("16:9");
        int u = -1;
        for (int i = 0; i < 5; i++)
            if (aspect == kUltraValue[i]) u = i;
        choice(menu_text(UI_SET_ULTRAWIDE), "video", "aspect", kUltra, 5, u, aspect.c_str(),
               menu_text(UI_SET_ULTRAWIDE_DESC));
    }
    static const Option kRes[] = {{nullptr, "0", UI_SET_RES_AUTO}, {nullptr, "1", UI_SET_RES_NATIVE},
                                  {"1.5x", "1.5"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}, {"6x", "6"}, {"8x", "8"}};
    static const float kResValue[] = {0, 1, 1.5f, 2, 3, 4, 6, 8};
    const float res = c.resolutionMultiplier.value_or(1.0f);
    int r = -1;
    for (int i = 0; i < 8; i++)
        if (kResValue[i] == res) r = i;
    choice(menu_text(UI_SET_RESOLUTION), "video", "resolution_multiplier", kRes, 8, r, nullptr,
           menu_text(UI_SET_RESOLUTION_DESC));
    toggle(menu_text(UI_SET_VSYNC), "video", "vsync", c.vsync.value_or(false), menu_text(UI_SET_VSYNC_DESC));
    static const Option kInterp[] = {{nullptr, "0", UI_SET_OFF}, {"120 fps", "120"}, {"180 fps", "180"}, {"240 fps", "240"},
                                     {"300 fps", "300"}, {"360 fps", "360"}};
    static const unsigned kInterpValue[] = {0, 120, 180, 240, 300, 360};
    const unsigned fi = c.frameInterpolationFps.value_or(0);
    int f = -1;
    for (int i = 0; i < 6; i++)
        if (kInterpValue[i] == fi) f = i;
    choice(menu_text(UI_SET_INTERP), "video", "frame_interpolation_fps", kInterp, 6, f, nullptr,
           menu_text(UI_SET_INTERP_DESC));
    toggle(menu_text(UI_SET_SHOW_FPS), "video", "show_fps", c.showFps.value_or(true));
}

void tab_sound(const RuntimeUserConfig &c) {
    heading(menu_text(UI_SET_VOLUME));
    volume(menu_text(UI_SET_MASTER), "volume", std::clamp(c.audioVolume.value_or(1.0f), 0.0f, 1.0f));
    volume(menu_text(UI_SET_MUSIC), "music_volume", std::clamp(c.audioMusicVolume.value_or(1.0f), 0.0f, 1.0f));
    volume(menu_text(UI_SET_SFX), "sound_effects_volume", std::clamp(c.audioSoundEffectsVolume.value_or(1.0f), 0.0f, 1.0f));
    volume(menu_text(UI_SET_VOICES), "voices_volume", std::clamp(c.audioVoicesVolume.value_or(1.0f), 0.0f, 1.0f));
    toggle(menu_text(UI_SET_MUTE), "audio", "muted", c.audioMuted.value_or(false));
}

void tab_controls(const RuntimeUserConfig &c) {
    heading(menu_text(UI_SET_KEYBOARD));
    keys_section(g_scale);
    heading(menu_text(UI_PAD_TITLE));
    pad_section(g_scale);
    heading(menu_text(UI_SET_WIIMOTE));
    toggle(menu_text(UI_SET_RUMBLE), "controller", "wii_rumble", c.wiiRumble.value_or(true), menu_text(UI_SET_RUMBLE_DESC));
    toggle(menu_text(UI_SET_PAD_RUMBLE), "controller", "rumble", c.rumbleEnabled.value_or(true));
    int_slider(menu_text(UI_SET_IR), "controller", "wii_ir_sensitivity", c.wiiIrSensitivity.value_or(3), 1, 5, "%d",
               menu_text(UI_SET_IR_DESC));
    static const Option kBar[] = {{nullptr, "\"below\"", UI_SET_BAR_BELOW}, {nullptr, "\"above\"", UI_SET_BAR_ABOVE}};
    choice(menu_text(UI_SET_BAR), "controller", "wii_sensor_bar", kBar, 2, c.wiiSensorBarAbove.value_or(false) ? 1 : 0);
    int_slider(menu_text(UI_SET_SPEAKER), "controller", "wii_speaker_volume", c.wiiSpeakerVolume.value_or(0x59), 0, 127,
               "%d");
    heading(menu_text(UI_SET_REAL));
    toggle(menu_text(UI_SET_REAL_USE), "controller", "wii_remotes", c.wiiRemotes.value_or(false),
           menu_text(UI_SET_REAL_USE_DESC));
    toggle(menu_text(UI_SET_PAIR), "controller", "wii_auto_pair", c.wiiAutoPair.value_or(true),
           menu_text(UI_SET_PAIR_DESC));
}

// The language names, each in its own script (ui_text_cat.h), in UiLanguage::kCatalog's order.
const char *lang_name(int i) { return menu_text((UiTextId)(UI_MENU_LANGNAME_FIRST + i)); }

int catalog_index(const std::string &lang) {
    for (int i = 0; i < (int)(sizeof UiLanguage::kCatalog / sizeof *UiLanguage::kCatalog); i++)
        if (lang == UiLanguage::kCatalog[i]) return i;
    return 0;
}

// [launcher] language (the 25 catalog languages, or the system's) and [game] language (the disc's three, or the
// launcher's when the disc has it), resolved as ui_language.h resolves them for the launcher and the game.
void tab_language(const RuntimeUserConfig &c) {
    constexpr int kCount = sizeof UiLanguage::kCatalog / sizeof *UiLanguage::kCatalog;
    const std::string setting = c.launcherLanguage.value_or("");
    char system[96];
    snprintf(system, sizeof system, menu_text(UI_SET_LANG_SYSTEM), lang_name(catalog_index(UiLanguage::Launcher(""))));
    label(menu_text(UI_SET_LAUNCHER_LANG), menu_text(UI_SET_LAUNCHER_LANG_DESC));
    const bool by_system = !UiLanguage::InCatalog(setting);
    if (ImGui::BeginCombo("##launcher", by_system ? system : lang_name(catalog_index(setting)),
                          ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable(system, by_system)) cfg_write("launcher", "language", "\"\"");
        for (int i = 0; i < kCount; i++)
            if (ImGui::Selectable(lang_name(i), !by_system && setting == UiLanguage::kCatalog[i]))
                cfg_write("launcher", "language", std::string("\"") + UiLanguage::kCatalog[i] + "\"");
        ImGui::EndCombo();
    }

    // The USA disc's languages: its French is Canada's and its Spanish Latin America's (LocalizeData/UsFrench,
    // UsSpanish), so they are named with those rows.
    static const struct {
        const char *code;
        UiTextId name;
    } kGame[] = {{"en", UI_MENU_LANGNAME_EN}, {"fr", UI_MENU_LANGNAME_FR}, {"es", UI_MENU_LANGNAME_ES_419}};
    const std::string game = c.gameLanguage.value_or("");
    const std::string resolved = UiLanguage::Game("", setting);
    char automatic[96];
    const char *resolved_name = "";
    for (const auto &g : kGame)
        if (resolved == g.code) resolved_name = menu_text(g.name);
    snprintf(automatic, sizeof automatic, menu_text(UI_SET_GAME_LANG_AUTO), resolved_name);
    int current = -1;
    for (int i = 0; i < 3; i++)
        if (game == kGame[i].code) current = i;
    label(menu_text(UI_SET_GAME_LANG), menu_text(UI_SET_GAME_LANG_DESC));
    if (ImGui::BeginCombo("##game", current < 0 ? automatic : menu_text(kGame[current].name))) {
        if (ImGui::Selectable(automatic, current < 0)) cfg_write("game", "language", "\"\"");
        for (int i = 0; i < 3; i++)
            if (ImGui::Selectable(menu_text(kGame[i].name), i == current))
                cfg_write("game", "language", std::string("\"") + kGame[i].code + "\"");
        ImGui::EndCombo();
    }
}

// A tab's name in the menu language with a fixed id after "###", so the selected tab stays when the language changes.
const char *tab_name(UiTextId text, const char *id) {
    static char buf[4][128];
    static int at;
    char *out = buf[at++ & 3];
    snprintf(out, sizeof buf[0], "%s###%s", menu_text(text), id);
    return out;
}

}   // namespace

void settings_select_tab(int tab) { g_want_tab = tab; }

bool settings_page(float w, float h, float scale, ImFont *head) {
    g_scale = scale;
    const float pad = 64 * scale;
    bool back = false;
    ImGui::SetNextWindowPos(ImVec2(pad, pad * 0.6f));
    ImGui::SetNextWindowSize(ImVec2(w - pad * 2, h - pad * 1.2f));
    ImGui::Begin("##settings", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
    if (ImGui::Button(menu_text(UI_LAUNCH_BACK)) ||
        (ImGui::IsKeyPressed(ImGuiKey_Escape) && !keys_capturing() && !pad_capturing()))
        back = true;
    ImGui::SameLine(0, 24 * scale);
    ImGui::PushFont(head);
    ImGui::TextUnformatted(menu_text(UI_LAUNCH_SETTINGS));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8 * scale));
    const RuntimeUserConfig &c = cfg();
    // (test) TWOXY_LAUNCHER_TAB=<0..3> selects that tab once
    static bool env_read = false;
    if (!env_read && getenv("TWOXY_LAUNCHER_TAB")) g_want_tab = atoi(getenv("TWOXY_LAUNCHER_TAB"));
    env_read = true;
    auto pick = [](int i) {
        ImGuiTabItemFlags f = g_want_tab == i ? ImGuiTabItemFlags_SetSelected : 0;
        return f;
    };
    // Each tab's rows scroll above the line that says where they are saved.
    const float body = ImGui::GetWindowHeight() - ImGui::GetCursorPosY() - ImGui::GetTextLineHeightWithSpacing() * 2 -
                       40 * scale;
    auto tab = [&](void (*draw)(const RuntimeUserConfig &)) {
        ImGui::BeginChild("##body", ImVec2(0, body));
        draw(c);
        ImGui::EndChild();
        ImGui::EndTabItem();
    };
    if (ImGui::BeginTabBar("##tabs")) {
        // "###id": the tab stays the same tab when its name changes language
        if (ImGui::BeginTabItem(tab_name(UI_SET_TAB_SCREEN, "screen"), nullptr, pick(0))) tab(tab_screen);
        if (ImGui::BeginTabItem(tab_name(UI_SET_TAB_SOUND, "sound"), nullptr, pick(1))) tab(tab_sound);
        if (ImGui::BeginTabItem(tab_name(UI_SET_TAB_CONTROLS, "controls"), nullptr, pick(2))) tab(tab_controls);
        if (ImGui::BeginTabItem(tab_name(UI_SET_TAB_LANGUAGE, "language"), nullptr, pick(3))) tab(tab_language);
        ImGui::EndTabBar();
        g_want_tab = -1;
    }
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetTextLineHeightWithSpacing() - 16 * scale);
    ImGui::TextColored(col4(LOOK_DIM), menu_text(UI_SET_SAVED_TO),
                       RuntimeConfigFile::PathToUtf8(cfg_user_dir() / RuntimeConfigFile::kConfigFileName).c_str());
    ImGui::End();
    return back;
}
