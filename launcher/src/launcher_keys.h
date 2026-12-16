// The keyboard part of the Controls tab: Aurora's UserData/keyboard_bindings.dat, read and written as the game does
// (third_party/aurora/lib/dolphin/pad/pad.cpp, load_keyboard_bindings and save_keyboard_bindings), with the layout
// and names of runtime/include/keyboard_preset.h.
#pragma once

// The rows of the keyboard section, drawn in the current window; scale: the page's UI scale.
void keys_section(float scale);

// True while a row waits for a key: Escape then cancels it instead of leaving the page.
bool keys_capturing();
