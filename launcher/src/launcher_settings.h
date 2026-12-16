// The launcher's Settings page (launcher_settings.cpp): screen and graphics, sound and controls, written to the game's
// Config.toml (launcher_cfg.h). ImGui's thread.
#pragma once
#include "imgui.h"

// The page over the whole w x h window; head: the title's font. true: Back was pressed (or Escape).
bool settings_page(float w, float h, float scale, ImFont *head);
