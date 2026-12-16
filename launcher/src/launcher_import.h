// Installing a mod from an archive or a folder (launcher_import.cpp): tools/mod/import.py in a child process, its
// result lines read by a thread. One at a time.
#pragma once

#include <string>

struct ImportState {
    bool running = false;
    int finished = 0;          // 1 installed, -1 failed, 0 nothing yet (or cleared)
    std::string done;          // the mod's folder name ("done <name> ...")
    std::string code, detail;  // "error <code> <detail>"; variants: the detail lists them, tab-separated
};

// path: a .zip, .rar or .7z (is_archive) or a folder; variant: one of an earlier "variants" list, or empty.
void import_start(const std::string &path, bool is_archive, const std::string &variant = "");
ImportState import_state();
void import_clear();
// The last archive or folder given, for a variant chosen after "variants".
const std::string &import_last_path();
bool import_last_is_archive();
