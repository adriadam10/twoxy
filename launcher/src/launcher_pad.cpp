// The gamepad section of the Controls tab (launcher_pad.h). Each row is one control of runtime/include/remote_mapping.h
// and its [controller] expr_* key of Config.toml: the default expression while the key is absent, "-" when it is
// empty. Choosing a row waits for the next button, stick or trigger on the first gamepad and writes its name as the
// expression ("`Button X`"), which wiimote_emu_bindings.cpp reads at the game's start.
#include "launcher_pad.h"

#include <SDL3/SDL.h>

#include <string.h>

#include <string>

#include "imgui.h"
#include "launcher_cfg.h"
#include "launcher_look.h"
#include "remote_mapping.h"
#include "ui_text.h"

namespace {

namespace RM = RemoteMapping;

constexpr float kPushed = 0.5f;   // an axis counts past half way, as InputExpr's kConditionThreshold

// The game's names of the controls, in RM::kControls' order; nullptr: the Remote's own print ("1", "-", "HOME").
constexpr UiTextId kText[RM::kControls.size()] = {
    UI_KEY_A, UI_KEY_B, UI_TEXT_COUNT, UI_TEXT_COUNT, UI_TEXT_COUNT, UI_KEY_PLUS, UI_TEXT_COUNT, UI_KEY_DPAD_UP,
    UI_KEY_DPAD_DOWN, UI_KEY_DPAD_LEFT, UI_KEY_DPAD_RIGHT, UI_KEY_SHAKE, UI_KEY_C, UI_KEY_Z, UI_KEY_STICK_UP,
    UI_KEY_STICK_DOWN, UI_KEY_STICK_LEFT, UI_KEY_STICK_RIGHT, UI_KEY_POINT_UP, UI_KEY_POINT_DOWN, UI_KEY_POINT_LEFT,
    UI_KEY_POINT_RIGHT, UI_KEY_POINT_CENTER,
};
constexpr const char *kPrint[RM::kControls.size()] = {
    nullptr, nullptr, "1", "2", "-", nullptr, "HOME", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

const char *control_name(size_t i) { return kText[i] != UI_TEXT_COUNT ? menu_text(kText[i]) : kPrint[i]; }

std::string expression(size_t i) {
    const auto &saved = cfg().controllerExpressions;
    const auto it = saved.find(RM::kControls[i].configKey);
    return it == saved.end() ? RM::kControls[i].defaultExpr : it->second;
}

SDL_Gamepad *first_gamepad() {
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    SDL_Gamepad *pad = nullptr;
    if (ids && count > 0) {
        pad = SDL_GetGamepadFromID(ids[0]);   // already open when ImGui's backend drives the menu with it
        if (!pad) pad = SDL_OpenGamepad(ids[0]);
    }
    SDL_free(ids);
    return pad;
}

// A face button's print on this gamepad (A, Cross...), English as the keyboard's key names.
const char *face_label(SDL_Gamepad *pad, SDL_GamepadButton button) {
    switch (pad ? SDL_GetGamepadButtonLabel(pad, button) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
    default: return nullptr;
    }
}

enum Family { kXbox, kPlayStation, kNintendo };

Family family(SDL_Gamepad *pad) {
    switch (pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_UNKNOWN) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return kPlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE: return kNintendo;
    default: return kXbox;
    }
}

// An input as the gamepad prints it (Xbox, PlayStation, Nintendo), in English as the keyboard's key names; the
// D-pad with the menu's own words. The sticks' directions are words: the fonts have no arrows.
std::string input_label(SDL_Gamepad *pad, const RM::GamepadInput &in) {
    struct Print {
        const char *name, *xbox, *ps, *nintendo;
    };
    static constexpr Print kPrints[] = {
        {"Shoulder L", "LB", "L1", "L"},       {"Shoulder R", "RB", "R1", "R"},
        {"Trigger L", "LT", "L2", "ZL"},       {"Trigger R", "RT", "R2", "ZR"},
        {"Thumb L", "LS click", "L3", "LS click"}, {"Thumb R", "RS click", "R3", "RS click"},
        {"Start", "Menu", "Options", "+"},     {"Back", "View", "Share", "-"},
        {"Guide", "Xbox", "PS", "Home"},
        {"Left X-", "LS left", "LS left", "LS left"},     {"Left X+", "LS right", "LS right", "LS right"},
        {"Left Y+", "LS up", "LS up", "LS up"},           {"Left Y-", "LS down", "LS down", "LS down"},
        {"Right X-", "RS left", "RS left", "RS left"},    {"Right X+", "RS right", "RS right", "RS right"},
        {"Right Y+", "RS up", "RS up", "RS up"},          {"Right Y-", "RS down", "RS down", "RS down"},
    };
    if (!in.axis && in.id <= SDL_GAMEPAD_BUTTON_NORTH)
        if (const char *label = face_label(pad, (SDL_GamepadButton)in.id)) return label;
    if (!in.axis && in.id >= SDL_GAMEPAD_BUTTON_DPAD_UP && in.id <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
        return menu_text((UiTextId)(UI_KEY_DPAD_UP + (in.id - SDL_GAMEPAD_BUTTON_DPAD_UP)));
    const Family f = family(pad);
    for (const Print &p : kPrints)
        if (!strcmp(p.name, in.name)) return f == kXbox ? p.xbox : f == kPlayStation ? p.ps : p.nintendo;
    return in.name;
}

// What a binding shows: "-" unbound, the print of a single input (input_label), the expression itself for anything
// longer (written by hand or imported from Dolphin).
std::string shown(const std::string &text, SDL_Gamepad *pad) {
    if (text.empty()) return "-";
    if (text.size() > 2 && text.front() == '`' && text.back() == '`' && text.find('`', 1) == text.size() - 1) {
        const std::string name = text.substr(1, text.size() - 2);
        for (const RM::GamepadInput &in : RM::kGamepadInputs)
            if (name == in.name) return input_label(pad, in);
        return name;
    }
    return text;
}

bool pushed(SDL_Gamepad *pad, const RM::GamepadInput &in) {
    if (!in.axis) return SDL_GetGamepadButton(pad, (SDL_GamepadButton)in.id);
    return SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)in.id) * in.sign / 32767.0f > kPushed;
}

// The row waiting for an input; held: what was already pushed when it started, so only a new push counts.
struct Capture {
    int row = -1;
    bool held[RM::kGamepadInputs.size()] = {};
    bool open = false;
    bool release = false;   // after a bind: the gamepad stays out of ImGui's navigation until it is let go
};
Capture g_cap;

void set_navigation(bool on) {
    ImGuiIO &io = ImGui::GetIO();
    if (on) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    else io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
}

bool any_pushed(SDL_Gamepad *pad) {
    for (const RM::GamepadInput &in : RM::kGamepadInputs)
        if (pushed(pad, in)) return true;
    return false;
}

void write(size_t row, const std::string &text) {
    cfg_write("controller", RM::kControls[row].configKey, RuntimeConfigFile::FormatString(text));
}

void begin_capture(int row, SDL_Gamepad *pad) {
    g_cap.row = row;
    for (size_t i = 0; i < RM::kGamepadInputs.size(); i++) g_cap.held[i] = pushed(pad, RM::kGamepadInputs[i]);
    g_cap.open = true;   // opened by capture_popup, outside the row's ID scope
    set_navigation(false);   // the gamepad's buttons are the answer now, not menu moves
}

void end_capture() {
    g_cap.row = -1;
    g_cap.release = true;
    ImGui::CloseCurrentPopup();
}

void capture_popup(SDL_Gamepad *pad, float scale) {
    if (g_cap.open) ImGui::OpenPopup("##padcapture");
    g_cap.open = false;
    if (!ImGui::BeginPopupModal("##padcapture", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar))
        return;
    const int row = g_cap.row;
    ImGui::Text(menu_text(UI_PAD_PRESS), control_name(row));
    ImGui::Dummy(ImVec2(0, 6 * scale));
    if (ImGui::Button(menu_text(UI_KEY_CLEAR))) {
        write(row, "");
        end_capture();
    } else {
        ImGui::SameLine();
        if (ImGui::Button(menu_text(UI_CANCEL)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || !pad) {
            end_capture();
        } else {
            for (size_t i = 0; i < RM::kGamepadInputs.size(); i++) {
                const bool now = pushed(pad, RM::kGamepadInputs[i]);
                if (now && !g_cap.held[i]) {
                    const std::string text = std::string("`") + RM::kGamepadInputs[i].name + "`";
                    // An input does one thing, as a key does in the keyboard rows: the row that had it is cleared.
                    for (size_t other = 0; other < RM::kControls.size(); other++)
                        if ((int)other != row && expression(other) == text) write(other, "");
                    write(row, text);
                    end_capture();
                    break;
                }
                g_cap.held[i] = now;
            }
        }
    }
    ImGui::EndPopup();
}

void row(size_t i, SDL_Gamepad *pad, float scale) {
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(control_name(i));
    ImGui::TableNextColumn();
    ImGui::PushID((int)i);
    const std::string text = expression(i), label = shown(text, pad);
    ImGui::BeginDisabled(!pad);
    if (ImGui::Button(label.c_str(), ImVec2(200 * scale, 0))) begin_capture((int)i, pad);
    ImGui::EndDisabled();
    if (label != text && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", text.c_str());   // the expression the game reads
    ImGui::PopID();
}

}   // namespace

bool pad_capturing() { return g_cap.row >= 0; }

void pad_section(float scale) {
    SDL_Gamepad *pad = first_gamepad();
    if (g_cap.release && (!pad || !any_pushed(pad))) {
        g_cap.release = false;
        set_navigation(true);
    }
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x * 0.95f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(LOOK_DIM), "%s",
                       menu_text(pad ? UI_PAD_DESC : UI_PAD_NONE));
    ImGui::PopTextWrapPos();
    if (ImGui::BeginTable("##pad", 4)) {
        for (size_t i = 0; i < RM::kControls.size(); i++) row(i, pad, scale);
        ImGui::EndTable();
    }
    if (ImGui::Button(menu_text(UI_PAD_RESET)))
        for (size_t i = 0; i < RM::kControls.size(); i++) write(i, RM::kControls[i].defaultExpr);
    capture_popup(pad, scale);
}
