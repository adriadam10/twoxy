// The launcher's main page (launcher_home.cpp): logo and title, Play, the connected controllers, the menu rows, Quit,
// the status line and the GitHub link, with a short intro and a cursor a controller moves. ImGui's thread.
#pragma once
#include <SDL3/SDL.h>

#include "imgui.h"

enum HomeAction { HOME_NONE, HOME_PLAY, HOME_SETTINGS, HOME_CONTROLS, HOME_MODS, HOME_QUIT, HOME_OPEN_LOG, HOME_DISMISS };

struct HomeView {
    SDL_Renderer *ren;     // for the GitHub mark (launcher_brand.h)
    float scale;           // the interface's scale (menu_look_scale)
    ImFont *big, *head, *item;
    bool shot;             // a test shot: every animation at its end
    double intro_t0;       // ImGui time the page was first shown (launcher_intro), 0 for none
    bool game_found;       // WiiCompiled was found: Play works
    const char *note;      // the last game's end when it was not a normal one, or ""
    bool note_log;         // the note is a game that stopped with an error: buttons to its log and to close it
    const char *gpu_warn;  // no graphics card can run the game (launcher_gpu.h): the line, or nullptr
    const char *gpu_help;  // and what to install, under it
};

// The page over the whole w x h window; what was chosen this frame.
HomeAction home_page(float w, float h, const HomeView &v);
