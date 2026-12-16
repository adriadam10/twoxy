// The keyboard section of the Controls tab (launcher_keys.h). The file is Aurora's own (pad.cpp): "KBND", version 3
// (both little endian), zeros up to byte 32, then for each of the four ports one byte "keyboard on" followed by its
// 12 button bindings {s32 key, u16 pad button, 2 bytes padding} and its 10 axis bindings {s32 key, u16 pad axis, s16
// influence}. The launcher edits player 1 only and keeps the other ports as it read them.
#include "launcher_keys.h"

#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "imgui.h"
#include "keyboard_preset.h"
#include "launcher_cfg.h"
#include "launcher_look.h"
#include "ui_text.h"
#include "shim/rt_log.h"

namespace {

namespace KP = KeyboardPreset;

struct ButtonBinding {
    int32_t key;
    uint16_t pad;
    uint16_t padding;
};
struct AxisBinding {
    int32_t key;
    uint16_t pad;
    int16_t influence;
};
static_assert(sizeof(ButtonBinding) == 8 && sizeof(AxisBinding) == 8);   // as PADKeyButtonBinding, PADKeyAxisBinding

struct Port {
    uint8_t on = 0;
    std::array<ButtonBinding, KP::kButtonCount> buttons{};
    std::array<AxisBinding, KP::kAxisCount> axes{};
};

constexpr int kPorts = 4;   // PAD_MAX_CONTROLLERS
constexpr char kMagic[4] = {'K', 'B', 'N', 'D'};
constexpr uint32_t kVersion = 3;
constexpr size_t kDataStart = 32;   // pad.cpp seek_aligned
// Aurora's ids, in its order (pad.cpp kUnboundKeys, kUnboundKeyAxes; dolphin/pad.h): a file with others is not ours.
constexpr uint16_t kPadButtons[KP::kButtonCount] = {0x0100, 0x0200, 0x0400, 0x0800, 0x1000, 0x0010,
                                                    0x0040, 0x0020, 0x0008, 0x0004, 0x0001, 0x0002};
constexpr uint16_t kPadAxes[KP::kAxisCount] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

std::array<Port, kPorts> g_ports;
std::filesystem::path g_file;
std::filesystem::file_time_type g_stamp{};
std::string g_error;

Port unbound() {
    Port p;
    for (int i = 0; i < KP::kButtonCount; i++) p.buttons[i] = {KP::kUnbound, kPadButtons[i], 0};
    for (int i = 0; i < KP::kAxisCount; i++) p.axes[i] = {KP::kUnbound, kPadAxes[i], 0};
    return p;
}

// The file as Aurora reads it; anything it would refuse leaves every port unbound and off, as the game then does.
void load() {
    g_ports.fill(unbound());
    std::ifstream in(g_file, std::ios::binary);
    if (!in) return;
    char head[kDataStart] = {};
    in.read(head, sizeof head);
    uint32_t version = 0;
    memcpy(&version, head + 4, 4);
    if (!in || memcmp(head, kMagic, 4) != 0 || version != kVersion) {
        rt_log("launcher: %s is not Aurora's keyboard file version 3; left as it is until a key changes",
               g_file.string().c_str());
        return;
    }
    std::array<Port, kPorts> ports;
    for (Port &p : ports) {
        in.read(reinterpret_cast<char *>(&p.on), 1);
        in.read(reinterpret_cast<char *>(p.buttons.data()), sizeof p.buttons);
        in.read(reinterpret_cast<char *>(p.axes.data()), sizeof p.axes);
        if (!in) return;
        for (int i = 0; i < KP::kButtonCount; i++)
            if (p.buttons[i].pad != kPadButtons[i]) p.buttons = unbound().buttons;
        for (int i = 0; i < KP::kAxisCount; i++)
            if (p.axes[i].pad != kPadAxes[i]) p.axes = unbound().axes;
    }
    g_ports = ports;
}

// Written whole to a temporary file and renamed over the old one, as Aurora's open_atomic_file.
void save() {
    std::filesystem::path tmp = g_file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        char head[kDataStart] = {};
        memcpy(head, kMagic, 4);
        memcpy(head + 4, &kVersion, 4);
        out.write(head, sizeof head);
        for (const Port &p : g_ports) {
            out.write(reinterpret_cast<const char *>(&p.on), 1);
            out.write(reinterpret_cast<const char *>(p.buttons.data()), sizeof p.buttons);
            out.write(reinterpret_cast<const char *>(p.axes.data()), sizeof p.axes);
        }
        if (!out) {
            g_error = menu_format(UI_ERR_WRITE, g_file.string().c_str());
            return;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tmp, g_file, ec);
    g_error = ec ? menu_format(UI_ERR_WRITE, g_file.string().c_str()) + ": " + ec.message() : "";
    g_stamp = std::filesystem::last_write_time(g_file, ec);
}

// Read again when the file is new to us or the game changed it (its F10 bar writes the same file).
void refresh() {
    const std::filesystem::path file = cfg_user_dir() / "keyboard_bindings.dat";
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(file, ec);
    if (file == g_file && (ec ? std::filesystem::file_time_type{} : stamp) == g_stamp) return;
    g_file = file;
    g_stamp = ec ? std::filesystem::file_time_type{} : stamp;
    load();
}

void apply_preset(Port &p) {
    for (int i = 0; i < KP::kButtonCount; i++) p.buttons[i].key = KP::kButtons[i];
    for (int i = 0; i < KP::kAxisCount; i++) {
        p.axes[i].key = KP::kAxes[i];
        p.axes[i].influence = KP::kAxes[i] == KP::kUnbound ? 0 : 1;   // as the game's ApplyKeyboardPreset
    }
}

// The game's names of the controls (keyboard_preset.h kButtonNames, kAxisNames, in English for the game's F10 menu) in
// the menu language: the same rows, nullptr where it has none.
constexpr UiTextId kButtonText[KP::kButtonCount] = {
    UI_KEY_A, UI_KEY_B, UI_TEXT_COUNT, UI_TEXT_COUNT, UI_KEY_PLUS, UI_KEY_Z, UI_KEY_C, UI_TEXT_COUNT,
    UI_KEY_DPAD_UP, UI_KEY_DPAD_DOWN, UI_KEY_DPAD_LEFT, UI_KEY_DPAD_RIGHT,
};
constexpr UiTextId kAxisText[KP::kAxisCount] = {
    UI_KEY_STICK_RIGHT, UI_KEY_STICK_LEFT, UI_KEY_STICK_UP, UI_KEY_STICK_DOWN, UI_TEXT_COUNT,
    UI_TEXT_COUNT, UI_TEXT_COUNT, UI_TEXT_COUNT, UI_TEXT_COUNT, UI_TEXT_COUNT,
};

// A row's control: index < kButtonCount a button, else an axis; nullptr for the ones not shown.
const char *control_name(int row) {
    const bool button = row < KP::kButtonCount;
    const char *english = button ? KP::kButtonNames[row] : KP::kAxisNames[row - KP::kButtonCount];
    const UiTextId text = button ? kButtonText[row] : kAxisText[row - KP::kButtonCount];
    return english && text != UI_TEXT_COUNT ? menu_text(text) : english;   // "1" and "2" are as they are
}

std::string key_name(int key) {
    switch (key) {
    case KP::kUnbound: return "-";
    case KP::kMouseLeft: return menu_text(UI_KEY_MOUSE_LEFT);
    case KP::kMouseMiddle: return menu_text(UI_KEY_MOUSE_MIDDLE);
    case KP::kMouseRight: return menu_text(UI_KEY_MOUSE_RIGHT);
    case KP::kMouseX1: return menu_text(UI_KEY_MOUSE_X1);
    case KP::kMouseX2: return menu_text(UI_KEY_MOUSE_X2);
    default: {
        // SDL's key names stay as they are, in English: the keyboard's own labels
        const char *name = key > 0 && key < SDL_SCANCODE_COUNT ? SDL_GetScancodeName((SDL_Scancode)key) : "";
        if (*name) return name;
        char buf[64];
        snprintf(buf, sizeof buf, menu_text(UI_KEY_KEY), key);
        return buf;
    }
    }
}

// The row waiting for a key: a button index, or kButtonCount + an axis index; -1: none.
struct Capture {
    int row = -1;
    bool keys[SDL_SCANCODE_COUNT] = {};   // held when it started: only a new press counts
    uint32_t mouse = 0;
    bool open = false;
};
Capture g_cap;

int &row_key(Port &p, int row) { return row < KP::kButtonCount ? p.buttons[row].key : p.axes[row - KP::kButtonCount].key; }

void begin_capture(int row) {
    g_cap.row = row;
    int count = 0;
    const bool *keys = SDL_GetKeyboardState(&count);
    for (int i = 0; i < SDL_SCANCODE_COUNT; i++) g_cap.keys[i] = i < count && keys[i];
    g_cap.mouse = SDL_GetMouseState(nullptr, nullptr);
    g_cap.open = true;   // opened by capture_popup, outside the row's ID scope, where it is looked for
}

void bind(int row, int key) {
    Port &p = g_ports[0];
    // A key does one thing: the row that had it before is left unbound.
    if (key != KP::kUnbound)
        for (int r = 0; r < KP::kButtonCount + KP::kAxisCount; r++)
            if (r != row && row_key(p, r) == key) row_key(p, r) = KP::kUnbound;
    row_key(p, row) = key;
    if (row >= KP::kButtonCount) p.axes[row - KP::kButtonCount].influence = key == KP::kUnbound ? 0 : 1;
    save();
}

// The popup that takes the next key or mouse button; Escape or Cancel leave the row as it was, Clear unbinds it.
void capture_popup(float scale) {
    if (g_cap.open) ImGui::OpenPopup("##capture");
    g_cap.open = false;
    if (!ImGui::BeginPopupModal("##capture", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
        return;
    const int row = g_cap.row;
    const char *name = control_name(row);
    ImGui::Text(menu_text(UI_KEY_PRESS), name ? name : "?");
    ImGui::Dummy(ImVec2(0, 6 * scale));
    bool done = false;
    if (ImGui::Button(menu_text(UI_KEY_CLEAR))) {
        bind(row, KP::kUnbound);
        done = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(menu_text(UI_CANCEL)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) done = true;
    const bool over = ImGui::IsAnyItemHovered();
    int count = 0;
    const bool *keys = SDL_GetKeyboardState(&count);
    for (int i = 1; i < count && i < SDL_SCANCODE_COUNT && !done; i++) {
        if (keys[i] && !g_cap.keys[i] && i != SDL_SCANCODE_ESCAPE) {
            bind(row, i);
            done = true;
        }
        g_cap.keys[i] = keys[i];
    }
    const uint32_t mouse = SDL_GetMouseState(nullptr, nullptr);
    for (int b = 1; b <= 5 && !done; b++)   // SDL's buttons 1-5: left, middle, right, side 1, side 2
        if (!over && (mouse & ~g_cap.mouse & SDL_BUTTON_MASK(b))) {
            bind(row, -1 - b);   // Aurora's PAD_KEY_MOUSE_LEFT (-2) .. PAD_KEY_MOUSE_X2 (-6), same order
            done = true;
        }
    g_cap.mouse = mouse;
    if (done) {
        g_cap.row = -1;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// One binding in a table of two name-and-key pairs per line.
void row(int index, const char *name, int key, float scale) {
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    ImGui::TableNextColumn();
    ImGui::PushID(index);
    if (ImGui::Button(key_name(key).c_str(), ImVec2(200 * scale, 0))) begin_capture(index);
    ImGui::PopID();
}

}   // namespace

bool keys_capturing() { return g_cap.row >= 0; }

void keys_section(float scale) {
    refresh();
    Port &p = g_ports[0];
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(menu_text(UI_KEY_PLAY));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", menu_text(UI_KEY_PLAY_DESC));
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x * 0.45f);
    bool on = p.on != 0;
    if (ImGui::Checkbox("##keyboard", &on)) {
        p.on = on;
        bool any = false;
        for (const auto &b : p.buttons) any |= b.key != KP::kUnbound;
        for (const auto &a : p.axes) any |= a.key != KP::kUnbound;
        if (on && !any) apply_preset(p);   // the game does the same when F10 turns it on (SetKeyboardActive)
        save();
    }
    if (!g_error.empty()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_WARN), "%s", g_error.c_str());
    if (!on) return;
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x * 0.95f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_DIM), "%s %s", menu_text(UI_KEY_SUMMARY),
                       menu_text(UI_KEY_SPIN));
    ImGui::PopTextWrapPos();
    if (ImGui::BeginTable("##keys", 4)) {
        for (int i = 0; i < KP::kAxisCount; i++)
            if (KP::kAxisNames[i]) row(KP::kButtonCount + i, control_name(KP::kButtonCount + i), p.axes[i].key, scale);
        for (int i = 0; i < KP::kButtonCount; i++)
            if (KP::kButtonNames[i]) row(i, control_name(i), p.buttons[i].key, scale);
        ImGui::EndTable();
    }
    if (ImGui::Button(menu_text(UI_KEY_RESET))) {
        apply_preset(p);
        save();
    }
    capture_popup(scale);
}
