// The Mods page (launcher_mods_page.h): the player's mods in their order, each with its switch, up and down, its
// Riivolution options and Delete. What it changes is written at once (launcher_mods.cpp); the game reads it when it
// starts.
#include "launcher_mods_page.h"

#include <stdio.h>
#include <stdlib.h>

#include <string>

#include <SDL3/SDL.h>

#include "launcher_cfg.h"
#include "launcher_look.h"
#include "launcher_mods.h"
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

}   // namespace

bool mods_page(float w, float h, float scale, ImFont *head) {
    static bool entered = false;
    static int open = -1;   // the mod whose options are shown
    static int confirm = -1;   // the mod Delete asks about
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
    const float body = ImGui::GetWindowHeight() - ImGui::GetCursorPosY() - ImGui::GetFrameHeightWithSpacing() -
                       40 * scale;
    ImGui::BeginChild("##body", ImVec2(0, body));
    if (open >= 0) {
        options_body(open, scale);
    } else {
        if (mods.empty())
            ImGui::TextColored(col4(LOOK_DIM), "No mods yet. A mod is a folder in the Mods folder: open it below and "
                                               "put one there, then come back to this page.");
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
    if (open < 0) {
        if (ImGui::Button("Open the Mods folder")) {
            const std::string url = "file://" + RuntimeConfigFile::PathToUtf8(mods_dir());
            SDL_OpenURL(url.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Look again")) mods_scan();
        ImGui::SameLine();
        ImGui::TextColored(col4(LOOK_DIM), "The first mod in the list wins where two change the same file.");
    }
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
