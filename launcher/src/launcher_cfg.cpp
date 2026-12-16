// launcher_cfg.h on runtime_config.h's ParseConfig and WriteSettingFile.
#include "launcher_cfg.h"

#include <fstream>
#include <sstream>
#include <string>

#include "shim/rt_log.h"

namespace {
std::filesystem::path g_user_dir, g_file;
RuntimeUserConfig g_cfg;

std::filesystem::path portable_root(std::filesystem::path dir) {
    for (int level = 0; level <= RuntimeConfigFile::kPortableSearchDepth; ++level) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(dir / RuntimeConfigFile::kPortableMarkerFileName, ec)) return dir;
        const auto parent = dir.parent_path();
        if (parent.empty() || parent == dir) break;
        dir = parent;
    }
    return {};
}

void reload() {
    std::ifstream in(g_file, std::ios::binary);
    g_cfg = in ? RuntimeConfigFile::ParseConfig(in, RuntimeConfigFile::PathToUtf8(g_file)) : RuntimeUserConfig{};
}
}   // namespace

void cfg_open(const char *game_exe) {
    std::filesystem::path root;
    if (game_exe && *game_exe)
        root = portable_root(std::filesystem::path(reinterpret_cast<const char8_t *>(game_exe)).parent_path());
    g_user_dir = root.empty() ? RuntimeConfigFile::ApplicationDataDirectory()
                              : root / RuntimeConfigFile::kPortableUserDataDirectoryName;
    g_file = g_user_dir / RuntimeConfigFile::kConfigFileName;
    reload();
    rt_log("launcher: settings %s", RuntimeConfigFile::PathToUtf8(g_file).c_str());
}

const std::filesystem::path &cfg_user_dir() { return g_user_dir; }

const RuntimeUserConfig &cfg() { return g_cfg; }

bool cfg_write(std::string_view section, std::string_view key, std::string_view value) {
    const bool ok = RuntimeConfigFile::WriteSettingFile(g_file, section, key, value);
    rt_log("launcher: [%.*s] %.*s = %.*s%s", (int)section.size(), section.data(), (int)key.size(), key.data(),
           (int)value.size(), value.data(), ok ? "" : " (not written)");
    reload();
    return ok;
}

bool cfg_reset() {
    std::string kept, line, section;
    {
        std::ifstream in(g_file, std::ios::binary);
        while (std::getline(in, line)) {
            const size_t open = line.find_first_not_of(" \t");
            if (open != std::string::npos && line[open] == '[') {
                const size_t close = line.find(']', open);
                section = line.substr(open + 1, close == std::string::npos ? 0 : close - open - 1);
            }
            // whole sections, kept line by line: a value spread over lines (overlay_roots) stays whole
            if (section == "paths") kept += line + "\n";
        }
    }
    while (kept.size() > 1 && kept.ends_with("\n\n")) kept.pop_back();   // the blank lines before the next section
    std::ostringstream out;
    out << kept;
    if (g_cfg.launcherLanguage)
        out << "\n[launcher]\nlanguage = " << RuntimeConfigFile::FormatString(*g_cfg.launcherLanguage) << "\n";
    if (g_cfg.gameLanguage) out << "\n[game]\nlanguage = " << RuntimeConfigFile::FormatString(*g_cfg.gameLanguage) << "\n";
    std::filesystem::path tmp = g_file;
    tmp += ".tmp";
    bool ok = static_cast<bool>(std::ofstream(tmp, std::ios::binary | std::ios::trunc) << out.str());
    std::error_code ec;
    if (ok) std::filesystem::rename(tmp, g_file, ec);
    ok = ok && !ec;
    rt_log("launcher: settings reset%s", ok ? "" : " (not written)");
    reload();
    return ok;
}
