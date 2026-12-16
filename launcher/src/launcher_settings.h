// The launcher's Settings page (launcher_settings.cpp): screen and graphics, sound and controls, written to the game's
// Config.toml (launcher_cfg.h). ImGui's thread.
#pragma once
#include "imgui.h"

// The page over the whole w x h window; head: the title's font. true: Back was pressed (or Escape).
bool settings_page(float w, float h, float scale, ImFont *head);
// The tab the page shows when it is next drawn: 0 screen, 1 sound, 2 controls, 3 language (the main page's controller
// row opens the controls).
void settings_select_tab(int tab);
