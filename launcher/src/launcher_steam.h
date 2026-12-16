// Add to Steam (launcher_steam.cpp): the launcher draws Steam's library images from the logo, then
// tools/steam/steam.py adds twoxy as a non-Steam game to every Steam user on this PC, with those images, for Big
// Picture and the Steam Deck's Gaming Mode. From mkw-recomp's Tools page (launcher.cpp steam_add, steam_art_draw;
// MIT, same author). ImGui's thread, the script on a thread of its own.
#pragma once

#include <filesystem>
#include <string>

struct SteamState {
    bool running = false;
    int finished = 0;          // 1 added, -1 failed, 0 not run
    int updated = 0, profiles = 0;
    bool steam_running = false;   // Steam reads its shortcuts at start: it needs a restart to show the game
    std::string code, detail;     // when it failed: steam.py's code ("nosteam", "io", "tools") and its detail
};

// exe: what the shortcut starts (the launcher, or the AppImage). Nothing while a run is on its way.
void steam_add(const std::filesystem::path &exe);
SteamState steam_state();
