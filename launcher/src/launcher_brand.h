// The GitHub and Discord marks of the start screen's links, and twoxy's logo (launcher_brand.cpp). ImGui's thread.
#pragma once
#include <SDL3/SDL.h>

#include "imgui.h"

enum Brand { BRAND_GITHUB, BRAND_DISCORD, BRAND_LOGO, BRAND_COUNT };

// The mark of b, px pixels square, as a texture of ren: GitHub's and Discord's white on clear, drawn with a tint
// (ImDrawList::AddImage's col) to take the link's colour; the logo in its own colours (drawn untinted). Made once per
// size; nullptr when it could not be made.
ImTextureID launcher_brand_icon(SDL_Renderer *ren, Brand b, int px);
// The textures made, before ren goes.
void launcher_brand_free(void);
