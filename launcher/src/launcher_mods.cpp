// The player's mods (launcher_mods.h): a scan of <UserData>/Mods, their switches in Config.toml's [paths] and their
// Riivolution choices in Dolphin's config file. The XML is read with the runtime's own parser
// (runtime/include/hle/riivolution_contract.h), so what the page lists is what the game will apply.
#include "launcher_mods.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

#include "hle/riivolution_contract.h"
#include "launcher_cfg.h"
#include "shim/rt_log.h"
#include "ui_text.h"

namespace fs = std::filesystem;
namespace RC = RiivolutionContract;

namespace {

constexpr const char *kGameId = "SB4E01";   // the one disc twoxy builds (README: USA, rev 0)
constexpr const char *kConfigName = "SB4E.xml";   // riivolution.cpp: the first four letters of the game id

std::vector<Mod> g_mods;
fs::path g_dir;
std::string g_error;

std::string read_text(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

std::string utf8(const fs::path &p) { return RuntimeConfigFile::PathToUtf8(p); }

// "Mods/<dir>", as Config.toml names it: relative to the file, so a portable folder can move.
std::string root_of(const std::string &dir) { return "Mods/" + dir; }

bool is_texture(const fs::path &p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return (ext == ".png" || ext == ".dds") && p.filename().string().rfind("tex1_", 0) == 0;
}

// The XML options of one mod, with the choices its config file remembers.
void read_riivolution(Mod &m, const fs::path &root) {
    std::error_code ec;
    std::vector<fs::path> xmls;
    for (const auto &e : fs::directory_iterator(root / "riivolution", ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".xml") xmls.push_back(e.path());
    std::sort(xmls.begin(), xmls.end());
    std::optional<RC::Config> config;
    if (const std::string text = read_text(root / "riivolution" / "config" / kConfigName); !text.empty())
        config = RC::ParseConfigString(text);
    bool mine = false, code = false, other = false;
    for (const fs::path &x : xmls) {
        auto disc = RC::ParseString(read_text(x));
        if (!disc) continue;
        if (!disc->IsValidForGame(kGameId, std::nullopt, std::nullopt)) {
            other = true;
            continue;
        }
        mine = true;
        if (config) RC::ApplyConfigDefaults(*disc, *config);
        for (const auto &p : disc->patches) code |= !p.memoryPatches.empty();
        for (const auto &s : disc->sections)
            for (const auto &o : s.options) {
                ModChoice c{x.filename().string(), s.name, o.name, o.id.empty() ? s.name + o.name : o.id, {},
                            o.selectedChoice};
                for (const auto &ch : o.choices) c.choices.push_back(ch.name);
                if (c.selected > c.choices.size()) c.selected = 0;
                m.options.push_back(std::move(c));
            }
    }
    m.kind = code ? ModKind::Code : mine ? ModKind::Riivolution : other ? ModKind::OtherGame : ModKind::Unknown;
}

Mod read_mod(const fs::path &root) {
    Mod m;
    m.dir = root.filename().string();
    m.title = m.dir;
    // mod.json's "title" (written by the import): a plain search, the launcher has no JSON reader
    if (const std::string j = read_text(root / "mod.json"); !j.empty()) {
        const size_t k = j.find("\"title\"");
        const size_t a = k == std::string::npos ? k : j.find('"', j.find(':', k) + 1);
        const size_t b = a == std::string::npos ? a : j.find('"', a + 1);
        if (b != std::string::npos && b > a + 1) m.title = j.substr(a + 1, b - a - 1);
    }
    std::error_code ec;
    int textures = 0, files = 0;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        files++;
        textures += is_texture(it->path());
    }
    if (fs::is_directory(root / "riivolution", ec)) {
        read_riivolution(m, root);
        m.files = files;
    }
    if (m.kind == ModKind::Unknown && textures > 0) {
        m.kind = ModKind::Textures;
        m.files = textures;
    }
    return m;
}

std::vector<std::string> read_order() {
    std::vector<std::string> order;
    std::istringstream in(read_text(g_dir / "order.txt"));
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] != '#') order.push_back(line);
    }
    return order;
}

void write_order() {
    std::ofstream out(g_dir / "order.txt", std::ios::binary | std::ios::trunc);
    out << "# The order of the mods on the Mods page; the first one wins. The launcher writes this file.\n";
    for (const Mod &m : g_mods) out << m.dir << "\n";
}

// [paths] overlay_roots and texture_roots: our enabled mods in order, then whatever else the player listed by hand.
void write_roots() {
    const RuntimeUserConfig &c = cfg();
    std::set<std::string> ours;
    for (const Mod &m : g_mods) ours.insert(root_of(m.dir));
    auto list = [&](ModKind kind, const std::vector<std::string> &before) {
        std::string v = "[";
        auto add = [&](const std::string &r) {
            if (v.size() > 1) v += ", ";
            v += RuntimeConfigFile::FormatString(r);
        };
        for (const Mod &m : g_mods)
            if (m.enabled && m.kind == kind) add(root_of(m.dir));
        for (const std::string &r : before)
            if (!ours.count(r)) add(r);
        return v + "]";
    };
    bool ok = cfg_write("paths", "overlay_roots", list(ModKind::Riivolution, c.overlayRoots));
    const std::vector<std::string> textures_before = cfg().textureRoots;
    ok = cfg_write("paths", "texture_roots", list(ModKind::Textures, textures_before)) && ok;
    // a texture pack needs Aurora's replacements on; turning the last one off leaves the switch as it is
    bool any_textures = false;
    for (const Mod &m : g_mods) any_textures |= m.enabled && m.kind == ModKind::Textures;
    if (any_textures && !cfg().textureReplacements.value_or(false))
        ok = cfg_write("video", "texture_replacements", "true") && ok;
    g_error = ok ? "" : "Could not write Config.toml";
}

void write_choices(const Mod &m) {
    const fs::path dir = g_dir / m.dir / "riivolution" / "config";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream out(dir / kConfigName, std::ios::binary | std::ios::trunc);
    out << "<riivolution version=\"2\">\n";
    for (const ModChoice &c : m.options) {
        std::string id;   // XML-escaped
        for (char ch : c.key) id += ch == '&' ? "&amp;" : ch == '"' ? "&quot;" : ch == '<' ? "&lt;" : std::string(1, ch);
        out << "  <option id=\"" << id << "\" default=\"" << c.selected << "\" />\n";
    }
    out << "</riivolution>\n";
    if (!out) g_error = menu_format(UI_ERR_WRITE, utf8(dir / kConfigName).c_str());
}

}   // namespace

void mods_scan() {
    g_dir = cfg_user_dir() / "Mods";
    std::error_code ec;
    fs::create_directories(g_dir, ec);
    std::map<std::string, Mod> found;
    for (const auto &e : fs::directory_iterator(g_dir, ec))
        if (e.is_directory(ec) && e.path().filename().string()[0] != '.') {
            Mod m = read_mod(e.path());
            found.emplace(m.dir, std::move(m));
        }
    const RuntimeUserConfig &c = cfg();
    auto listed = [](const std::vector<std::string> &roots, const std::string &r) {
        return std::find(roots.begin(), roots.end(), r) != roots.end();
    };
    g_mods.clear();
    for (const std::string &d : read_order())
        if (auto it = found.find(d); it != found.end()) {
            g_mods.push_back(std::move(it->second));
            found.erase(it);
        }
    for (auto &[d, m] : found) g_mods.push_back(std::move(m));   // new folders: at the end, by name
    for (Mod &m : g_mods)
        m.enabled = listed(m.kind == ModKind::Textures ? c.textureRoots : c.overlayRoots, root_of(m.dir));
    write_order();
}

const std::vector<Mod> &mods_list() { return g_mods; }
const fs::path &mods_dir() { return g_dir; }
const std::string &mods_error() { return g_error; }

void mods_set_enabled(int index, bool on) {
    Mod &m = g_mods.at(index);
    if (m.kind != ModKind::Riivolution && m.kind != ModKind::Textures) return;
    m.enabled = on;
    std::error_code ec;
    if (on && m.kind == ModKind::Riivolution &&
        !fs::exists(g_dir / m.dir / "riivolution" / "config" / kConfigName, ec)) {
        for (ModChoice &c : m.options)
            if (c.selected == 0 && !c.choices.empty()) c.selected = 1;
        write_choices(m);
    }
    write_roots();
    rt_log("launcher: mod %s %s", m.dir.c_str(), on ? "on" : "off");
}

void mods_move(int index, int delta) {
    const int to = index + delta;
    if (to < 0 || to >= (int)g_mods.size()) return;
    std::swap(g_mods[index], g_mods[to]);
    write_order();
    write_roots();
}

void mods_choose(int index, int option, unsigned choice) {
    Mod &m = g_mods.at(index);
    ModChoice &c = m.options.at(option);
    if (choice > c.choices.size()) return;
    c.selected = choice;
    write_choices(m);
}

bool mods_delete(int index) {
    const Mod m = g_mods.at(index);
    std::error_code ec;
    fs::remove_all(g_dir / m.dir, ec);
    if (ec) {
        g_error = menu_format(UI_ERR_DELETE, utf8(g_dir / m.dir).c_str(), ec.message().c_str());
        return false;
    }
    g_mods.erase(g_mods.begin() + index);
    write_order();
    if (m.enabled) {
        // the root is gone from the list, so write_roots would keep it as one the player listed: drop it first
        g_mods.push_back(m);
        g_mods.back().enabled = false;
        write_roots();
        g_mods.pop_back();
    }
    rt_log("launcher: mod %s deleted", m.dir.c_str());
    return true;
}
