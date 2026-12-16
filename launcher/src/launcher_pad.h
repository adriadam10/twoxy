// The gamepad part of the Controls tab: which gamepad input is each Wii Remote and Nunchuk control, as the
// [controller] expr_* keys of Config.toml (runtime/include/remote_mapping.h), which the game's emulated Remote reads.
#pragma once

// The rows of the gamepad section, drawn in the current window; scale: the page's UI scale.
void pad_section(float scale);

// True while a row waits for a gamepad input: Escape then cancels it instead of leaving the page.
bool pad_capturing();
