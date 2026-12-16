// The game's settings file as the launcher sees it (launcher_cfg.cpp): the Config.toml in the game's UserData, read
// and written with the runtime's own code (runtime/include/runtime_config.h), so the launcher and the game never
// disagree on a key, a default or a range. ImGui's thread.
#pragma once
#include <string_view>

#include "runtime_config.h"

// Where the game keeps its user state: <root>/UserData when a portable.txt sits in the game's folder or up to four
// above it (as the runtime looks from its own executable), else the shared one (~/.local/share/WiiCompiled,
// %LOCALAPPDATA%\WiiCompiled). game_exe: WiiCompiled's path; empty: the launcher's own folder decides.
void cfg_open(const char *game_exe);
const std::filesystem::path &cfg_user_dir();
const RuntimeUserConfig &cfg();   // the file as last read (an absent or broken file: every value unset)
// One key of one section, value already in TOML ("true", "0.5", "\"borderless\""); the file is read again after.
bool cfg_write(std::string_view section, std::string_view key, std::string_view value);
// Every setting back to the game's default: the file keeps only [paths] (the disc, the mods switched on) and the
// languages of [launcher] and [game], as they were; the file is read again after.
bool cfg_reset();
