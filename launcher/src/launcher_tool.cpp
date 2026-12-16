// The Python tools of launcher_tool.h. The package layout is mkw-recomp's (launcher_setup.cpp find_tool: setup/python
// and setup/src/tools beside the executable); a checkout's is twoxy's, with the system's Python.
#include "launcher_tool.h"

#include <stdlib.h>

#include <filesystem>
#include <string_view>

namespace fs = std::filesystem;

namespace {

fs::path g_exe_dir;

fs::path from_utf8(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string to_utf8(const fs::path &p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

// The first of names found in a folder of PATH.
fs::path on_path(std::initializer_list<const char *> names) {
    const char *path = getenv("PATH");
#ifdef _WIN32
    const char sep = ';';
#else
    const char sep = ':';
#endif
    std::string_view rest = path ? path : "";
    while (!rest.empty()) {
        const size_t end = rest.find(sep);
        const fs::path dir = from_utf8(std::string(rest.substr(0, end)));
        for (const char *n : names) {
            std::error_code ec;
            if (!dir.empty() && fs::is_regular_file(dir / n, ec)) return dir / n;
        }
        if (end == std::string_view::npos) break;
        rest.remove_prefix(end + 1);
    }
    return {};
}

}   // namespace

void tool_set_exe_dir(const char *exe_dir) { g_exe_dir = from_utf8(exe_dir); }

bool tool_find(const char *rel, std::string &python, std::string &script) {
    std::error_code ec;
#ifdef _WIN32
    const fs::path packaged = g_exe_dir / "setup" / "python" / "python.exe";
    const fs::path system = on_path({"python.exe", "python3.exe"});
#else
    const fs::path packaged = g_exe_dir / "setup" / "python" / "bin" / "python3";
    const fs::path system = on_path({"python3", "python"});
#endif
    const fs::path packaged_script = g_exe_dir / "setup" / "src" / "tools" / from_utf8(rel);
    if (fs::is_regular_file(packaged, ec) && fs::is_regular_file(packaged_script, ec)) {
        python = to_utf8(packaged), script = to_utf8(packaged_script);
        return true;
    }
    const fs::path checkout_script = (g_exe_dir / ".." / ".." / "tools" / from_utf8(rel)).lexically_normal();
    if (!system.empty() && fs::is_regular_file(checkout_script, ec)) {
        python = to_utf8(system), script = to_utf8(checkout_script);
        return true;
    }
    return false;
}
