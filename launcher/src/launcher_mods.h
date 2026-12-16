// The player's mods (launcher_mods.cpp), each a folder in <UserData>/Mods. What the game reads is Config.toml's
// [paths]: a Riivolution mod (riivolution/*.xml) is on when it is in overlay_roots, a texture pack (Dolphin's file
// names) when it is in texture_roots; the first one listed wins over the ones below. The order of every mod, on or
// off, is Mods/order.txt. A Riivolution option's choice is <mod>/riivolution/config/SB4E.xml, Dolphin's file, which
// the runtime reads (runtime/src/hle/storage/riivolution.cpp).
#pragma once

#include <filesystem>
#include <string>
#include <vector>

enum class ModKind {
    Riivolution,   // riivolution/*.xml for this game, files only: the game reads it as a layer of its disc
    Textures,      // .png or .dds files named as Dolphin dumps them
    Code,          // its XML patches the game's code in memory (Syati, Kamek): the recomp cannot run that yet
    OtherGame,     // a Riivolution XML for another game or region
    Unknown,       // nothing the game reads
};

struct ModChoice {
    std::string xml;       // the XML's file name, for the label when a mod has several
    std::string section;
    std::string option;    // its name as shown
    std::string key;       // its id in the config file (Dolphin: the id, else section + name)
    std::vector<std::string> choices;   // without "Disabled", which is choice 0
    unsigned selected = 0;
};

struct Mod {
    std::string dir;     // the folder's name in Mods
    std::string title;   // mod.json's "title", else the folder's name
    ModKind kind = ModKind::Unknown;
    bool enabled = false;
    int files = 0;       // texture files, or files under the folder for a Riivolution mod
    std::vector<ModChoice> options;
};

// Scans Mods again: folders added, removed or renamed by hand show up.
void mods_scan();
const std::vector<Mod> &mods_list();
const std::filesystem::path &mods_dir();

// Turns a mod on or off (only Riivolution and texture mods). The first time a Riivolution mod is turned on without
// a config file, each option goes to its first choice, so that it does something.
void mods_set_enabled(int index, bool on);
// Moves a mod one place up (-1) or down (+1).
void mods_move(int index, int delta);
// Sets option o of mod i to choice c (0: disabled) and writes the mod's config file.
void mods_choose(int index, int option, unsigned choice);
// Deletes the mod's folder (and its place in Config.toml).
bool mods_delete(int index);
// The last thing that failed, for a line on the page; empty when all went well.
const std::string &mods_error();
