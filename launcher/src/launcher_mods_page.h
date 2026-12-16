// The Mods page of the launcher (launcher_mods_page.cpp), over the mods of launcher_mods.h.
#pragma once

#include <SDL3/SDL.h>

#include "imgui.h"

// Draws the page; true when the player leaves it (Back or Escape). win: the file dialogs' parent; ren: GameBanana's
// pictures become its textures.
bool mods_page(float w, float h, float scale, ImFont *head, SDL_Window *win, SDL_Renderer *ren);
