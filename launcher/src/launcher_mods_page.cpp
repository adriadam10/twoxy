// The Mods page (launcher_mods_page.h): the player's mods in their order, each with its switch, up and down, its
// Riivolution options and Delete. What it changes is written at once (launcher_mods.cpp); the game reads it when it
// starts.
#include "launcher_mods_page.h"

#include <stdio.h>
#include <stdlib.h>

#include <filesystem>
#include <mutex>
#include <string>

#include <SDL3/SDL.h>

#include "launcher_cfg.h"
#include "launcher_import.h"
#include "launcher_look.h"
#include "launcher_mods.h"
#include "mods_browse.h"
#include "shim/launcher_text.h"

namespace {

ImVec4 col4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

const char *kind_text(const Mod &m, char *buf, size_t size) {
    switch (m.kind) {
    case ModKind::Riivolution:
        snprintf(buf, size, "Riivolution, %d file%s, %zu option%s", m.files, m.files == 1 ? "" : "s",
                 m.options.size(), m.options.size() == 1 ? "" : "s");
        break;
    case ModKind::Textures: snprintf(buf, size, "Texture pack, %d textures", m.files); break;
    case ModKind::Code: snprintf(buf, size, "Changes the game's code (Syati or Kamek): not compatible yet"); break;
    case ModKind::OtherGame: snprintf(buf, size, "Made for another game or region, not Super Mario Galaxy 2 (USA)"); break;
    case ModKind::Unknown: snprintf(buf, size, "Nothing the game reads: no riivolution folder and no textures"); break;
    }
    return buf;
}

// The options of one Riivolution mod, as Dolphin's dialog lists them: a section heading, then each option's choice.
void options_body(int index, float scale) {
    const Mod &m = mods_list()[index];
    std::string section = "\x01";
    for (size_t o = 0; o < m.options.size(); o++) {
        const ModChoice &c = m.options[o];
        if (c.section != section) {
            section = c.section;
            ImGui::Dummy(ImVec2(0, 6 * scale));
            ImGui::TextColored(col4(LOOK_HEADING), "%s", section.empty() ? c.xml.c_str() : section.c_str());
            ImGui::Separator();
        }
        ImGui::PushID((int)o);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(c.option.c_str());
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x * 0.45f);
        ImGui::SetNextItemWidth(ImGui::GetWindowContentRegionMax().x * 0.5f);
        const char *shown = c.selected == 0 ? "Disabled" : c.choices[c.selected - 1].c_str();
        if (ImGui::BeginCombo("##c", shown)) {
            for (unsigned k = 0; k <= c.choices.size(); k++)
                if (ImGui::Selectable(k == 0 ? "Disabled" : c.choices[k - 1].c_str(), k == c.selected))
                    mods_choose(index, (int)o, k);
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    if (m.options.empty()) ImGui::TextColored(col4(LOOK_DIM), "This mod has no options: it is all or nothing.");
}

// What a file or folder dialog picked: SDL may call back on another thread, so the UI thread takes it from here.
std::mutex g_pick_lock;
std::string g_pick;
bool g_pick_archive = false;

void SDLCALL on_pick(void *archive, const char *const *list, int) {
    if (!list || !list[0]) return;   // cancelled, or the dialog failed
    std::lock_guard<std::mutex> lock(g_pick_lock);
    g_pick = list[0];
    g_pick_archive = archive != nullptr;
}

// The install row under the list: the buttons, or the install's progress and how it ended.
void install_row(SDL_Window *win) {
    {
        std::lock_guard<std::mutex> lock(g_pick_lock);
        if (!g_pick.empty()) import_start(g_pick, g_pick_archive), g_pick.clear();
    }
    static int was = 0;
    const ImportState s = import_state();
    if (s.finished != was && s.finished == 1) mods_scan();   // the new folder into the list
    was = s.finished;
    if (s.running) {
        ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), ImVec2(ImGui::GetContentRegionAvail().x * 0.4f, 0), "");
        ImGui::SameLine();
        ImGui::TextColored(col4(LOOK_DIM), "Installing %s", import_last_path().c_str());
        return;
    }
    static const SDL_DialogFileFilter kArchives[] = {{"Mod archive (.zip, .rar, .7z)", "zip;rar;7z"}};
    if (ImGui::Button("Install from a file"))
        SDL_ShowOpenFileDialog(on_pick, (void *)1, win, kArchives, 1, nullptr, false);
    ImGui::SameLine();
    if (ImGui::Button("Install from a folder")) SDL_ShowOpenFolderDialog(on_pick, nullptr, win, nullptr, false);
    ImGui::SameLine();
    if (ImGui::Button("Open the Mods folder")) {
        const std::string url = "file://" + RuntimeConfigFile::PathToUtf8(mods_dir());
        SDL_OpenURL(url.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Look again")) mods_scan();
    if (s.finished > 0) {
        ImGui::TextColored(col4(LOOK_OK), "Installed %s: switch it on in the list.", s.done.c_str());
    } else if (s.finished < 0 && s.code == "variants") {
        // one button per mod the archive holds (import.py lists their folders, tab-separated)
        ImGui::TextUnformatted("This archive holds several mods. Which one?");
        size_t at = 0;
        for (int k = 0; at <= s.detail.size(); k++) {
            const size_t end = s.detail.find('\t', at);
            const std::string v = s.detail.substr(at, end - at);
            ImGui::PushID(k);
            if (k) ImGui::SameLine();
            if (ImGui::Button(v.c_str())) import_start(import_last_path(), import_last_is_archive(), v);
            ImGui::PopID();
            if (end == std::string::npos) break;
            at = end + 1;
        }
    } else if (s.finished < 0) {
        const char *why = s.code == "layout" ? "No Riivolution folder (riivolution/*.xml) and no Dolphin textures inside"
                          : s.code == "name" ? "Already installed, or no usable name"
                          : s.code == "unpack" ? "This archive cannot be opened here (a .rar or .7z needs bsdtar)"
                          : s.code == "big" ? "Too large for a mod"
                                            : "The install failed";
        ImGui::TextColored(col4(LOOK_BAD), "%s (%s %s)", why, s.code.c_str(), s.detail.c_str());
    } else {
        ImGui::TextColored(col4(LOOK_DIM), "The first mod in the list wins where two change the same file.");
    }
}

}   // namespace

bool mods_page(float w, float h, float scale, ImFont *head, SDL_Window *win, SDL_Renderer *ren) {
    static bool entered = false;
    static int open = -1;   // the mod whose options are shown
    static int confirm = -1;   // the mod Delete asks about
    // the two tabs: the player's mods, and GameBanana's (TWOXY_LAUNCHER_MODS_FIND=1 opens the second, for shots)
    static int find_tab = getenv("TWOXY_LAUNCHER_MODS_FIND") ? 1 : 0;
    if (!entered) {
        mods_scan();
        entered = true;
        open = -1;
        // (test) TWOXY_LAUNCHER_MODS_TOGGLE=<folder>[,<folder>...] switches those once, as their boxes do;
        // TWOXY_LAUNCHER_MODS_OPEN=<folder> shows that mod's options
        static bool tested = false;
        const auto &list = mods_list();
        for (int i = 0; !tested && i < (int)list.size(); i++) {
            const char *t = getenv("TWOXY_LAUNCHER_MODS_TOGGLE");
            const std::string want = t ? "," + std::string(t) + "," : "";
            if (want.find("," + list[i].dir + ",") != std::string::npos) mods_set_enabled(i, !list[i].enabled);
            if (const char *o = getenv("TWOXY_LAUNCHER_MODS_OPEN"); o && list[i].dir == o) open = i;
        }
        // (test) TWOXY_LAUNCHER_MODS_INSTALL=<archive or folder> installs it once, as the buttons do
        if (const char *p = getenv("TWOXY_LAUNCHER_MODS_INSTALL"); p && !tested) {
            const std::string s = p;
            import_start(s, !std::filesystem::is_directory(std::filesystem::path(reinterpret_cast<const char8_t *>(p))));
        }
        tested = true;
    }
    const float pad = 64 * scale;
    bool back = false;
    ImGui::SetNextWindowPos(ImVec2(pad, pad * 0.6f));
    ImGui::SetNextWindowSize(ImVec2(w - pad * 2, h - pad * 1.2f));
    ImGui::Begin("##mods", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
    const bool esc = ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
    if (ImGui::Button(menu_text(UI_LAUNCH_BACK)) || esc) {
        if (open >= 0) open = -1;
        else back = true;
    }
    ImGui::SameLine(0, 24 * scale);
    ImGui::PushFont(head);
    const auto &mods = mods_list();
    ImGui::TextUnformatted(open >= 0 ? mods[open].title.c_str() : menu_text(UI_LAUNCH_MODS));
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 8 * scale));
    if (open < 0) {
        if (ImGui::RadioButton("Installed", find_tab == 0)) find_tab = 0;
        ImGui::SameLine();
        if (ImGui::RadioButton("GameBanana", find_tab == 1)) find_tab = 1;
        ImGui::Separator();
    }
    if (open < 0 && find_tab == 1) {
        if (mods_browse_draw(ren)) find_tab = 0;   // an install started: show it on the list
        ImGui::End();
        if (back) entered = false;
        return back;
    }
    const float body = ImGui::GetWindowHeight() - ImGui::GetCursorPosY() - ImGui::GetFrameHeightWithSpacing() * 2 -
                       40 * scale;
    ImGui::BeginChild("##body", ImVec2(0, body));
    if (open >= 0) {
        options_body(open, scale);
    } else {
        if (mods.empty())
            ImGui::TextColored(col4(LOOK_DIM), "No mods yet: install one from GameBanana or from a file below.");
        char detail[160];
        for (int i = 0; i < (int)mods.size(); i++) {
            const Mod &m = mods[i];
            ImGui::PushID(i);
            const bool usable = m.kind == ModKind::Riivolution || m.kind == ModKind::Textures;
            bool on = m.enabled;
            ImGui::BeginDisabled(!usable);
            if (ImGui::Checkbox("##on", &on)) mods_set_enabled(i, on);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextUnformatted(m.title.c_str());
            // up, down, options and delete on the right
            const ImGuiStyle &st = ImGui::GetStyle();
            const float bw = ImGui::GetFrameHeight();
            const float opt = ImGui::CalcTextSize("Options").x + st.FramePadding.x * 2;
            const float del = ImGui::CalcTextSize("Delete").x + st.FramePadding.x * 2;
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - bw * 2 - opt - del - st.ItemSpacing.x * 3);
            ImGui::BeginDisabled(i == 0);
            if (ImGui::ArrowButton("##up", ImGuiDir_Up)) mods_move(i, -1);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == (int)mods.size());
            if (ImGui::ArrowButton("##down", ImGuiDir_Down)) mods_move(i, +1);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(m.kind != ModKind::Riivolution);
            if (ImGui::Button("Options")) open = i;
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Delete")) confirm = i;
            const ImU32 tone = usable ? LOOK_DIM : m.kind == ModKind::Unknown ? LOOK_OFF : LOOK_WARN;
            ImGui::TextColored(col4(tone), "%s", kind_text(m, detail, sizeof detail));
            ImGui::Separator();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    if (open < 0) install_row(win);
    if (!mods_error().empty()) ImGui::TextColored(col4(LOOK_BAD), "%s", mods_error().c_str());
    if (confirm >= 0 && !ImGui::IsPopupOpen("##delete")) ImGui::OpenPopup("##delete");
    if (ImGui::BeginPopupModal("##delete", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
        ImGui::Text("Delete %s and its files?", confirm >= 0 ? mods[confirm].title.c_str() : "");
        if (ImGui::Button("Delete")) {
            mods_delete(confirm);
            confirm = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            confirm = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::End();
    if (back) entered = false;   // scanned again on the next visit
    return back;
}
