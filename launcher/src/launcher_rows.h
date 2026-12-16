// The rows the Settings tabs are made of (launcher_rows.cpp): a label on the left and its control on the right half,
// each written to the game's Config.toml as soon as it changes (launcher_cfg). ImGui's thread.
#pragma once
#include <string>

#include "imgui.h"
#include "ui_text.h"

// The page's UI scale, for the rows' spacing; set at each draw.
void rows_scale(float scale);

// A row's label; the control drawn next goes on the same line, on the right half. note: its tooltip.
void label(const char *text, const char *note = nullptr);

void toggle(const char *text, const char *section, const char *key, bool value, const char *note = nullptr);

struct Option {
    const char *name;   // a name that is not translated (numbers), or nullptr: text's
    std::string toml;   // the value as TOML
    UiTextId text = UI_TEXT_COUNT;
    const char *shown() const { return name ? name : menu_text(text); }
};

// A choice among options; current: the index shown (-1: a value outside them, shown as other).
void choice(const char *text, const char *section, const char *key, const Option *options, int count, int current,
            const char *other = nullptr, const char *note = nullptr);

// A 0..1 volume of [audio] as a percentage; written when the slider is let go, not on every step of a drag.
void volume(const char *text, const char *key, float value);

void int_slider(const char *text, const char *section, const char *key, int value, int lo, int hi, const char *fmt,
                const char *note = nullptr);

void heading(const char *text);
