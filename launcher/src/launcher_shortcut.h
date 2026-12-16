// A desktop shortcut to the launcher, the system's own kind (launcher_shortcut.cpp): a .desktop file on Linux, on the
// desktop and in the applications menu, and a .lnk on the Windows desktop. Ported from mkw-recomp's
// plat_desktop_shortcut (platform/linux_sys.c, platform/win32_load.c; MIT, same author), on std::filesystem.
#pragma once

#include <filesystem>
#include <string>

// name: what the shortcut is called; exe: what it starts (the launcher, or the AppImage); icon: a PNG for Linux's
// entries (empty: a generic game icon; Windows takes exe's own). The shortcut's path goes to made. False when it
// could not be written.
bool desktop_shortcut(const std::string &name, const std::filesystem::path &exe, const std::filesystem::path &icon,
                      std::string &made);
