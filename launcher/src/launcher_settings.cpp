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
#include "launcher_look.h"
#include "shim/launcher_text.h"

namespace {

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
    const char *name;
    std::string toml;   // the value as TOML
};

// A choice among options; current: the index shown (-1: a value outside them, shown as other).
void choice(const char *text, const char *section, const char *key, const Option *options, int count, int current,
            const char *other = nullptr, const char *note = nullptr) {
    label(text, note);
    ImGui::PushID(key);
    const char *shown = current >= 0 ? options[current].name : (other ? other : "?");
    if (ImGui::BeginCombo("##v", shown)) {
        for (int i = 0; i < count; i++)
            if (ImGui::Selectable(options[i].name, i == current)) cfg_write(section, key, options[i].toml);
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
    heading("Window");
    static const Option kMode[] = {{"Window", "\"windowed\""}, {"Borderless", "\"borderless\""},
                                   {"Fullscreen", "\"exclusive\""}};
    const std::string mode = c.displayMode.value_or("windowed");
    int m = mode == "borderless" ? 1 : mode == "exclusive" ? 2 : 0;
    choice("Display mode", "video", "display_mode", kMode, 3, m);

    const bool wide = c.widescreen.value_or(true);   // the game's default (main.cpp, hle/sc.cpp)
    const unsigned ww = c.windowWidth.value_or(wide ? 854 : 640), wh = c.windowHeight.value_or(wide ? 480 : 528);
    static const unsigned kSizes[][2] = {{854, 480}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}};
    char other[32];
    snprintf(other, sizeof other, "%u x %u", ww, wh);
    label("Window size", "The game's window when it opens in a window");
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

    heading("Picture");
    static const Option kWide[] = {{"4:3", "false"}, {"16:9", "true"}};
    choice("Aspect ratio", "video", "widescreen", kWide, 2, wide ? 1 : 0, nullptr,
           "The game's own widescreen setting, as on the console");
    static const Option kRes[] = {{"Auto (the window's size)", "0"}, {"1x (native, 640 x 528)", "1"},
                                  {"1.5x", "1.5"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}, {"6x", "6"}, {"8x", "8"}};
    static const float kResValue[] = {0, 1, 1.5f, 2, 3, 4, 6, 8};
    const float res = c.resolutionMultiplier.value_or(1.0f);
    int r = -1;
    for (int i = 0; i < 8; i++)
        if (kResValue[i] == res) r = i;
    choice("Internal resolution", "video", "resolution_multiplier", kRes, 8, r, nullptr,
           "How sharp the 3D is drawn: higher asks more of the graphics card");
    toggle("Vertical sync", "video", "vsync", c.vsync.value_or(false), "Waits for the screen: no tearing, a little more latency");
    static const Option kInterp[] = {{"Off", "0"}, {"120 fps", "120"}, {"180 fps", "180"}, {"240 fps", "240"},
                                     {"300 fps", "300"}, {"360 fps", "360"}};
    static const unsigned kInterpValue[] = {0, 120, 180, 240, 300, 360};
    const unsigned fi = c.frameInterpolationFps.value_or(0);
    int f = -1;
    for (int i = 0; i < 6; i++)
        if (kInterpValue[i] == fi) f = i;
    choice("Frame interpolation", "video", "frame_interpolation_fps", kInterp, 6, f, nullptr,
           "Frames drawn between the game's 60 for high refresh screens");
    toggle("Show FPS", "video", "show_fps", c.showFps.value_or(true));
}

void tab_sound(const RuntimeUserConfig &c) {
    heading("Volume");
    volume("Master", "volume", std::clamp(c.audioVolume.value_or(1.0f), 0.0f, 1.0f));
    volume("Music", "music_volume", std::clamp(c.audioMusicVolume.value_or(1.0f), 0.0f, 1.0f));
    volume("Sound effects", "sound_effects_volume", std::clamp(c.audioSoundEffectsVolume.value_or(1.0f), 0.0f, 1.0f));
    volume("Voices", "voices_volume", std::clamp(c.audioVoicesVolume.value_or(1.0f), 0.0f, 1.0f));
    toggle("Mute", "audio", "muted", c.audioMuted.value_or(false));
}

void tab_controls(const RuntimeUserConfig &c) {
    heading("Keyboard and mouse");
    keys_section(g_scale);
    heading("Wii Remote");
    toggle("Rumble", "controller", "wii_rumble", c.wiiRumble.value_or(true), "The Remote's rumble, on the gamepad");
    toggle("Gamepad rumble", "controller", "rumble", c.rumbleEnabled.value_or(true));
    int_slider("Pointer sensitivity", "controller", "wii_ir_sensitivity", c.wiiIrSensitivity.value_or(3), 1, 5, "%d",
               "The console's sensor bar sensitivity (1-5)");
    static const Option kBar[] = {{"Below the screen", "\"below\""}, {"Above the screen", "\"above\""}};
    choice("Sensor bar", "controller", "wii_sensor_bar", kBar, 2, c.wiiSensorBarAbove.value_or(false) ? 1 : 0);
    int_slider("Remote speaker volume", "controller", "wii_speaker_volume", c.wiiSpeakerVolume.value_or(0x59), 0, 127,
               "%d");
    heading("Real Wii Remotes");
    toggle("Use real Wii Remotes", "controller", "wii_remotes", c.wiiRemotes.value_or(false),
           "Remotes paired over Bluetooth go to the game instead of the emulated one");
    toggle("Look for Remotes to pair", "controller", "wii_auto_pair", c.wiiAutoPair.value_or(true),
           "While none is connected, press 1+2 or SYNC on a Remote to pair it");
}

}   // namespace

bool settings_page(float w, float h, float scale, ImFont *head) {
    g_scale = scale;
    const float pad = 64 * scale;
    bool back = false;
    ImGui::SetNextWindowPos(ImVec2(pad, pad * 0.6f));
    ImGui::SetNextWindowSize(ImVec2(w - pad * 2, h - pad * 1.2f));
    ImGui::Begin("##settings", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
    if (ImGui::Button(menu_text(UI_LAUNCH_BACK)) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !keys_capturing()))
        back = true;
    ImGui::SameLine(0, 24 * scale);
    ImGui::PushFont(head);
    ImGui::TextUnformatted(menu_text(UI_LAUNCH_SETTINGS));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8 * scale));
    const RuntimeUserConfig &c = cfg();
    // (test) TWOXY_LAUNCHER_TAB=<0..2> selects that tab once
    static int want = getenv("TWOXY_LAUNCHER_TAB") ? atoi(getenv("TWOXY_LAUNCHER_TAB")) : -1;
    auto pick = [](int i) {
        ImGuiTabItemFlags f = want == i ? ImGuiTabItemFlags_SetSelected : 0;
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
        if (ImGui::BeginTabItem("Screen and graphics", nullptr, pick(0))) tab(tab_screen);
        if (ImGui::BeginTabItem("Sound", nullptr, pick(1))) tab(tab_sound);
        if (ImGui::BeginTabItem("Controls", nullptr, pick(2))) tab(tab_controls);
        ImGui::EndTabBar();
        want = -1;
    }
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetTextLineHeightWithSpacing() - 16 * scale);
    ImGui::TextColored(col4(LOOK_DIM), "Saved to %s; the game reads it when it starts.",
                       RuntimeConfigFile::PathToUtf8(cfg_user_dir() / RuntimeConfigFile::kConfigFileName).c_str());
    ImGui::End();
    return back;
}
