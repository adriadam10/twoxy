// The game's button icons for the device in use (glyphs.h). The textures glyph_icons.h knows are caught at
// GXInitTexObj (gx_texture.cpp), decoded once, and handed to Aurora as source-keyed replacements (the key a Dolphin
// texture pack uses, so the game's own texture is what is replaced, wherever it is loaded): drawn again and swapped
// whenever the icons change (Tick). Which icons: [controller] button_icons, or with "auto" the device used last
// (NoteKeyboard and NoteGamepad, from wiimote_emu_input.cpp and wiimote_emu_bindings.cpp) and the gamepad's family;
// what is drawn for each Wii control: the key Aurora's keyboard binds to it, or the first input of the gamepad
// mapping (remote_mapping.h).
#include "glyphs.h"

#include "glyph_draw.h"
#include "glyph_icons.h"
#include "input_bindings.h"
#include "keyboard_preset.h"
#include "remote_mapping.h"
#include "runtime_config.h"
#include "runtime_log.h"

#include <dolphin/gx.h>   // before aurora/texture.hpp, which names GXTexObj without including it
#include <aurora/texture.hpp>
#include <dolphin/pad.h>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>

#include <xxhash.h>

#include <atomic>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Glyphs {
namespace {

using GlyphIcons::Bindings;
using GlyphIcons::Pad;
using GlyphIcons::Source;
using GlyphIcons::Style;

#ifdef TWOXY_GLYPH_FONT_TTF
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"   // #embed in C++
const unsigned char kFont[] = {
#embed TWOXY_GLYPH_FONT_TTF
};
#pragma clang diagnostic pop
#endif

// ---- the device used last
enum class Device : uint8_t { None, Keyboard, Gamepad };
std::atomic<Device> g_device{Device::None};
std::atomic<Style> g_padStyle{Style::Xbox};

Style StyleOf(SDL_Gamepad* gamepad) {
    switch (gamepad ? SDL_GetGamepadType(gamepad) : SDL_GAMEPAD_TYPE_UNKNOWN) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return Style::PlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE: return Style::Nintendo;
    default: return Style::Xbox;
    }
}

bool KeyboardOn() {
    u32 count = 0;
    return PADGetKeyButtonBindings(0, &count) != nullptr;
}

Style CurrentStyle() {
    // TWOXY_BUTTON_ICONS (a test run's) over Config.toml's, as TWOXY_STAGE over its hacks
    const char* env = std::getenv("TWOXY_BUTTON_ICONS");
    const std::string setting = env && *env ? env : RuntimeConfigFile::ButtonIcons();
    if (setting == "wii") return Style::Wii;
    if (setting == "xbox") return Style::Xbox;
    if (setting == "playstation") return Style::PlayStation;
    if (setting == "nintendo") return Style::Nintendo;
    if (setting == "keyboard") return Style::Keyboard;
    switch (g_device.load()) {
    case Device::Keyboard: return Style::Keyboard;
    case Device::Gamepad:
        // a gamepad used last but unplugged since: the keyboard's, if it drives the Remote
        if (InputBindings::GamepadForPort(0) != nullptr || !KeyboardOn()) return g_padStyle.load();
        return Style::Keyboard;
    case Device::None: break;
    }
    // nothing pressed yet: a gamepad if one is there, else the keyboard if it drives the Remote
    if (SDL_Gamepad* gamepad = InputBindings::GamepadForPort(0)) return StyleOf(gamepad);
    return KeyboardOn() ? Style::Keyboard : Style::Wii;
}

// ---- the keyboard's bindings (Aurora's keyboard pad, as SampleInput maps it to the Remote)
Source KeySource(s32 code) {
    Source s;
    if (code <= -2 && code >= -6) {   // Aurora's mouse codes (keyboard_preset.h): left, middle, right, X1, X2
        static const int kMouse[] = {1, 2, 3, 4, 5};
        s.kind = Source::Kind::Mouse;
        s.mouse = kMouse[-2 - code];
        return s;
    }
    if (code < 0) return s;
    s.kind = Source::Kind::Key;
    switch (code) {
    case SDL_SCANCODE_UP: s.dirs = GLYPH_UP; return s;
    case SDL_SCANCODE_DOWN: s.dirs = GLYPH_DOWN; return s;
    case SDL_SCANCODE_LEFT: s.dirs = GLYPH_LEFT; return s;
    case SDL_SCANCODE_RIGHT: s.dirs = GLYPH_RIGHT; return s;
    case SDL_SCANCODE_SPACE: s.label = "Space"; return s;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: s.label = "Enter"; return s;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: s.label = "Shift"; return s;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: s.label = "Ctrl"; return s;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: s.label = "Alt"; return s;
    case SDL_SCANCODE_TAB: s.label = "Tab"; return s;
    case SDL_SCANCODE_BACKSPACE: s.label = "Bksp"; return s;
    case SDL_SCANCODE_ESCAPE: s.label = "Esc"; return s;
    case SDL_SCANCODE_CAPSLOCK: s.label = "Caps"; return s;
    default: break;
    }
    // the key's name in the layout in use ("W" on QWERTY is "Z" on AZERTY), ASCII only: the label font's range
    const char* name = SDL_GetKeyName(SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(code), SDL_KMOD_NONE, false));
    for (const char* p = name; p && *p && s.label.size() < 5; ++p) {
        if (static_cast<unsigned char>(*p) < 0x80) s.label += static_cast<char>(std::toupper(static_cast<unsigned char>(*p)));
    }
    if (s.label.empty()) s.label = "?";
    return s;
}

void KeyboardBindings(Bindings& b) {
    // Aurora's, or with the keyboard off (keyboard icons forced) the ones it would start with, in Aurora's order
    static const PADButton kOrder[KeyboardPreset::kButtonCount] = {
        PAD_BUTTON_A, PAD_BUTTON_B, PAD_BUTTON_X, PAD_BUTTON_Y, PAD_BUTTON_START, PAD_TRIGGER_Z,
        PAD_TRIGGER_L, PAD_TRIGGER_R, PAD_BUTTON_UP, PAD_BUTTON_DOWN, PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT,
    };
    PADKeyButtonBinding presetButtons[KeyboardPreset::kButtonCount];
    PADKeyAxisBinding presetAxes[KeyboardPreset::kAxisCount];
    for (int i = 0; i < KeyboardPreset::kButtonCount; ++i) presetButtons[i] = {KeyboardPreset::kButtons[i], kOrder[i]};
    for (int i = 0; i < KeyboardPreset::kAxisCount; ++i) {
        presetAxes[i] = {KeyboardPreset::kAxes[i], static_cast<PADAxis>(i), 0};
    }
    u32 count = 0;
    const PADKeyButtonBinding* buttons = PADGetKeyButtonBindings(0, &count);
    if (buttons == nullptr) buttons = presetButtons, count = KeyboardPreset::kButtonCount;
    for (u32 i = 0; i < count; ++i) {
        const Source s = KeySource(buttons[i].scancode);
        switch (buttons[i].padButton) {
        case PAD_BUTTON_A: b.control[GlyphIcons::kA] = s; break;
        case PAD_BUTTON_B: b.control[GlyphIcons::kB] = s; break;
        case PAD_BUTTON_X: b.control[GlyphIcons::kOne] = s; break;
        case PAD_BUTTON_Y: b.control[GlyphIcons::kTwo] = s; break;
        case PAD_BUTTON_START: b.control[GlyphIcons::kPlus] = s; break;
        case PAD_TRIGGER_Z: b.control[GlyphIcons::kZ] = s; break;
        case PAD_TRIGGER_L: b.control[GlyphIcons::kC] = s; break;
        case PAD_TRIGGER_R: b.control[GlyphIcons::kShake] = s; break;
        case PAD_BUTTON_UP: b.control[GlyphIcons::kUp] = s; break;
        case PAD_BUTTON_DOWN: b.control[GlyphIcons::kDown] = s; break;
        case PAD_BUTTON_LEFT: b.control[GlyphIcons::kLeft] = s; break;
        case PAD_BUTTON_RIGHT: b.control[GlyphIcons::kRight] = s; break;
        default: break;
        }
    }
    // the stick: its four keys on one keycap ("WASD") when they are letters, else arrows
    const PADKeyAxisBinding* axes = PADGetKeyAxisBindings(0, &count);
    if (axes == nullptr) axes = presetAxes, count = KeyboardPreset::kAxisCount;
    std::string keys[4];   // up, left, down, right
    for (u32 i = 0; i < count; ++i) {
        const int slot = axes[i].padAxis == PAD_AXIS_LEFT_Y_POS ? 0 : axes[i].padAxis == PAD_AXIS_LEFT_X_NEG ? 1
                       : axes[i].padAxis == PAD_AXIS_LEFT_Y_NEG ? 2 : axes[i].padAxis == PAD_AXIS_LEFT_X_POS ? 3 : -1;
        if (slot >= 0) keys[slot] = KeySource(axes[i].scancode).label;
    }
    b.stick.kind = Source::Kind::Key;
    if (keys[0].size() == 1 && keys[1].size() == 1 && keys[2].size() == 1 && keys[3].size() == 1) {
        b.stick.label = keys[0] + keys[1] + keys[2] + keys[3];
    } else {
        b.stick.dirs = GLYPH_UP | GLYPH_DOWN | GLYPH_LEFT | GLYPH_RIGHT;
    }
}

// ---- the gamepad's bindings: the first input each Remote control's expression reads
Pad PadOf(const std::string& name) {
    static const std::pair<const char*, Pad> kNames[] = {
        {"Button A", Pad::South}, {"Button B", Pad::East}, {"Button X", Pad::West}, {"Button Y", Pad::North},
        {"Shoulder L", Pad::ShoulderL}, {"Shoulder R", Pad::ShoulderR}, {"Trigger L", Pad::TriggerL},
        {"Trigger R", Pad::TriggerR}, {"Thumb L", Pad::ThumbL}, {"Thumb R", Pad::ThumbR}, {"Start", Pad::Start},
        {"Back", Pad::Back}, {"Guide", Pad::Guide}, {"Pad N", Pad::DpadUp}, {"Pad S", Pad::DpadDown},
        {"Pad W", Pad::DpadLeft}, {"Pad E", Pad::DpadRight},
    };
    for (const auto& [n, pad] : kNames) {
        if (name == n) return pad;
    }
    if (name.rfind("Left ", 0) == 0) return Pad::StickL;
    if (name.rfind("Right ", 0) == 0) return Pad::StickR;
    return Pad::None;
}

Source PadSource(const char* configKey, const char* fallback) {
    const auto& saved = RuntimeConfigFile::Get().controllerExpressions;
    const auto it = saved.find(configKey);
    const std::string text = it == saved.end() ? fallback : it->second;
    std::string name = text;
    if (const size_t open = text.find('`'); open != std::string::npos) {
        const size_t close = text.find('`', open + 1);
        name = text.substr(open + 1, close == std::string::npos ? std::string::npos : close - open - 1);
    }
    Source s;
    s.pad = PadOf(name);
    if (s.pad != Pad::None) s.kind = Source::Kind::Pad;
    return s;
}

void GamepadBindings(Bindings& b) {
    static const std::pair<const char*, GlyphIcons::Control> kKeys[] = {
        {"expr_remote_a", GlyphIcons::kA}, {"expr_remote_b", GlyphIcons::kB}, {"expr_remote_1", GlyphIcons::kOne},
        {"expr_remote_2", GlyphIcons::kTwo}, {"expr_remote_minus", GlyphIcons::kMinus},
        {"expr_remote_plus", GlyphIcons::kPlus}, {"expr_remote_home", GlyphIcons::kHome},
        {"expr_remote_up", GlyphIcons::kUp}, {"expr_remote_down", GlyphIcons::kDown},
        {"expr_remote_left", GlyphIcons::kLeft}, {"expr_remote_right", GlyphIcons::kRight},
        {"expr_remote_shake", GlyphIcons::kShake}, {"expr_nunchuk_c", GlyphIcons::kC},
        {"expr_nunchuk_z", GlyphIcons::kZ},
    };
    for (const RemoteMapping::Control& control : RemoteMapping::kControls) {
        for (const auto& [key, slot] : kKeys) {
            if (std::string(control.configKey) == key) b.control[slot] = PadSource(key, control.defaultExpr);
        }
        if (std::string(control.configKey) == "expr_nunchuk_up") b.stick = PadSource(control.configKey, control.defaultExpr);
    }
}

// A fingerprint of what the textures would show: when it changes they are drawn again.
std::string Fingerprint(Style style, const Bindings& b) {
    std::string f(1, static_cast<char>(style));
    const auto add = [&f](const Source& s) {
        f += static_cast<char>(s.kind);
        f += s.label;
        f += static_cast<char>(s.dirs);
        f += static_cast<char>(s.mouse);
        f += static_cast<char>(s.pad);
        f += '|';
    };
    for (const Source& s : b.control) add(s);
    add(b.stick);
    return f;
}

// ---- the textures
struct Seen {
    const GlyphIcons::Texture* texture;
    std::vector<uint8_t> original;                      // decoded, as the game has it
    std::unique_ptr<std::vector<uint8_t>> drawn;        // what Aurora holds now (its bytes must outlive the registration)
    aurora::texture::ReplacementRegistration registration;
};

std::mutex g_mutex;
std::vector<Seen> g_seen;
std::string g_fingerprint;   // what g_seen's replacements show
Style g_style = Style::Wii;
Bindings g_bindings;

void Replace(Seen& seen) {
    auto drawn = std::make_unique<std::vector<uint8_t>>(seen.original);
    aurora::texture::ReplacementRegistration next{};
    if (GlyphIcons::Redraw(*seen.texture, *drawn, g_style, g_bindings)) {
        const aurora::texture::TextureSourceKey key{
            .textureHash = seen.texture->hash,
            .width = seen.texture->width,
            .height = seen.texture->height,
            .format = seen.texture->format,
        };
        next = aurora::texture::register_replacement(
            key, aurora::texture::RawTextureReplacement{.bytes = {drawn->data(), drawn->size()},
                                                        .width = seen.texture->width,
                                                        .height = seen.texture->height,
                                                        .gxFormat = GX_TF_RGBA8_PC,
                                                        .label = seen.texture->name});
    }
    aurora::texture::unregister_replacement(seen.registration);
    seen.registration = next;
    seen.drawn = next.id != 0 ? std::move(drawn) : nullptr;
}

void Refresh(bool force) {
    const Style style = CurrentStyle();
    Bindings bindings;
    if (style == Style::Keyboard) KeyboardBindings(bindings);
    else if (style != Style::Wii) GamepadBindings(bindings);
    std::string fingerprint = Fingerprint(style, bindings);
    if (!force && fingerprint == g_fingerprint) return;
    static const char* const kNames[] = {"wii", "xbox", "playstation", "nintendo", "keyboard"};
    RT_LOGF(RT_TAG_GX, "glyphs: %s icons on %zu textures\n", kNames[static_cast<int>(style)], g_seen.size());
    g_fingerprint = std::move(fingerprint);
    g_style = style;
    g_bindings = bindings;
    for (Seen& seen : g_seen) Replace(seen);
}

void Font() {
#ifdef TWOXY_GLYPH_FONT_TTF
    static const bool once = (GlyphIcons::SetFont(kFont), true);
    (void)once;
#endif
}

}   // namespace

void OnTexObj(const void* texels, uint32_t width, uint32_t height, uint32_t format) {
    if (texels == nullptr) return;
    for (const GlyphIcons::Texture& t : GlyphIcons::Textures()) {
        if (t.width != width || t.height != height || t.format != format) continue;
        const size_t bytes = format == GX_TF_IA4 ? size_t{width} * height : size_t{width} * height * 2;
        const GlyphIcons::Texture* texture =
            GlyphIcons::Find(XXH64(texels, bytes, 0), width, height, format);
        if (texture == nullptr) return;
        std::lock_guard<std::mutex> lock(g_mutex);
        for (const Seen& seen : g_seen) {
            if (seen.texture == texture) return;
        }
        Font();
        RT_LOGF(RT_TAG_GX, "glyphs: %s found\n", texture->name);
        g_seen.push_back({texture, GlyphIcons::Decode(*texture, static_cast<const uint8_t*>(texels)), nullptr, {}});
        if (g_fingerprint.empty()) Refresh(true);
        else Replace(g_seen.back());
        return;
    }
}

void Tick() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_seen.empty()) Refresh(false);
}

void NoteKeyboard() {
    if (g_device.exchange(Device::Keyboard, std::memory_order_relaxed) != Device::Keyboard) {
        RT_LOGF(RT_TAG_HLE, "glyphs: keyboard in use\n");
    }
}

void NoteGamepad(SDL_Gamepad* gamepad) {
    g_padStyle.store(StyleOf(gamepad), std::memory_order_relaxed);
    if (g_device.exchange(Device::Gamepad, std::memory_order_relaxed) != Device::Gamepad) {
        RT_LOGF(RT_TAG_HLE, "glyphs: gamepad in use (%s)\n", SDL_GetGamepadName(gamepad));
    }
}

}   // namespace Glyphs
