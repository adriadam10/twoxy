// launcher_shortcut.h. Linux: twoxy.desktop in the desktop folder (XDG_DESKTOP_DIR of user-dirs.dirs, "$HOME/Escritorio"
// on a Spanish desktop, else ~/Desktop) and in ~/.local/share/applications, where its name matches the windows' app id
// ("twoxy", SDL_HINT_APP_ID), so Wayland compositors show its icon on the taskbar too. Windows: IShellLinkW saved through
// its IPersistFile on FOLDERID_Desktop (which follows a desktop moved to OneDrive).
#include "launcher_shortcut.h"

#include <cstdlib>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

namespace fs = std::filesystem;

#ifndef _WIN32
namespace {

fs::path home() {
    const char *h = getenv("HOME");
    return h && *h ? fs::path(h) : fs::path(".");
}

fs::path desktop_dir() {
    fs::path out = home() / "Desktop";
    const char *cfg = getenv("XDG_CONFIG_HOME");
    std::ifstream f(cfg && *cfg ? fs::path(cfg) / "user-dirs.dirs" : home() / ".config" / "user-dirs.dirs");
    for (std::string line; std::getline(f, line);) {
        constexpr std::string_view key = "XDG_DESKTOP_DIR=\"";
        if (line.rfind(key, 0) != 0) continue;
        std::string v = line.substr(key.size());
        const size_t end = v.find('"');
        if (end == std::string::npos) break;
        v.resize(end);
        out = v.rfind("$HOME", 0) == 0 ? fs::path(home().string() + v.substr(5)) : fs::path(v);
        break;
    }
    return out;
}

bool write_entry(const fs::path &path, const std::string &name, const fs::path &exe, const fs::path &icon) {
    const std::string e = exe.string();
    if (e.find_first_of("\"\\`$") != std::string::npos) return false;   // Exec quotes the path; these need escaping
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    {
        std::ofstream f(path, std::ios::trunc);
        f << "[Desktop Entry]\nType=Application\nName=" << name << "\nExec=\"" << e << "\"\nPath="
          << exe.parent_path().string() << "\nIcon=" << (icon.empty() ? std::string("applications-games") : icon.string())
          << "\nTerminal=false\nCategories=Game;\nStartupWMClass=twoxy\n";
        if (!f.flush()) {
            fs::remove(path, ec);
            return false;
        }
    }
    // KDE asks before starting a desktop launcher unless it is executable
    fs::permissions(path, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                    fs::perm_options::add, ec);
    return !ec;
}

} // namespace

bool desktop_shortcut(const std::string &name, const fs::path &exe, const fs::path &icon, std::string &made) {
    const fs::path path = desktop_dir() / "twoxy.desktop";
    if (!write_entry(path, name, exe, icon)) return false;
    // GNOME starts a desktop launcher only once it is trusted
    pid_t pid;
    std::string p = path.string();
    char *argv[] = {const_cast<char *>("gio"), const_cast<char *>("set"), p.data(),
                    const_cast<char *>("metadata::trusted"), const_cast<char *>("true"), nullptr};
    if (!posix_spawnp(&pid, "gio", nullptr, nullptr, argv, environ)) waitpid(pid, nullptr, 0);
    write_entry(home() / ".local/share/applications/twoxy.desktop", name, exe, icon);   // the menu's, best effort
    made = p;
    return true;
}

#else

bool desktop_shortcut(const std::string &name, const fs::path &exe, const fs::path &, std::string &made) {
    PWSTR desk = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desk))) return false;
    const fs::path link = fs::path(desk) / (fs::path(reinterpret_cast<const char8_t *>(name.c_str())).wstring() + L".lnk");
    CoTaskMemFree(desk);
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW *sl = nullptr;
    IPersistFile *pf = nullptr;
    const bool ok = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                               reinterpret_cast<void **>(&sl))) &&
                    SUCCEEDED(sl->SetPath(exe.c_str())) && SUCCEEDED(sl->SetWorkingDirectory(exe.parent_path().c_str())) &&
                    SUCCEEDED(sl->SetIconLocation(exe.c_str(), 0)) &&
                    SUCCEEDED(sl->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&pf))) &&
                    SUCCEEDED(pf->Save(link.c_str(), TRUE));
    if (pf) pf->Release();
    if (sl) sl->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    if (ok) {
        const std::u8string u = link.u8string();
        made.assign(u.begin(), u.end());
    }
    return ok;
}

#endif
