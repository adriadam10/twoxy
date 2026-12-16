// The Settings tabs' rows (launcher_rows.h), split from launcher_settings.cpp so the tabs in other files share them.
#include "launcher_rows.h"

#include <stdio.h>

#include <string>

#include "launcher_cfg.h"
#include "launcher_look.h"

namespace {

float g_scale = 1;

}   // namespace

void rows_scale(float scale) { g_scale = scale; }

static ImVec4 col4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void label(const char *text, const char *note) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    if (note && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", note);
    ImGui::SameLine(ImGui::GetWindowContentRegionMax().x * 0.45f);
    ImGui::SetNextItemWidth(ImGui::GetWindowContentRegionMax().x * 0.5f);
}

void toggle(const char *text, const char *section, const char *key, bool value, const char *note) {
    label(text, note);
    ImGui::PushID(key);
    bool v = value;
    if (ImGui::Checkbox("##v", &v)) cfg_write(section, key, v ? "true" : "false");
    ImGui::PopID();
}


void choice(const char *text, const char *section, const char *key, const Option *options, int count, int current,
            const char *other, const char *note) {
    label(text, note);
    ImGui::PushID(key);
    const char *shown = current >= 0 ? options[current].shown() : (other ? other : "?");
    if (ImGui::BeginCombo("##v", shown)) {
        for (int i = 0; i < count; i++)
            if (ImGui::Selectable(options[i].shown(), i == current)) cfg_write(section, key, options[i].toml);
        ImGui::EndCombo();
    }
    ImGui::PopID();
}

void volume(const char *text, const char *key, float value) {
    label(text);
    ImGui::PushID(key);
    float *drag = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("drag"), value);
    int pct = (int)(*drag * 100 + 0.5f);
    if (ImGui::SliderInt("##v", &pct, 0, 100, "%d %%")) *drag = pct / 100.0f;
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        char v[16];
        snprintf(v, sizeof v, "%.2f", *drag);
        cfg_write("audio", key, v);
    }
    if (!ImGui::IsItemActive()) *drag = value;   // follows the file when not dragged
    ImGui::PopID();
}

void int_slider(const char *text, const char *section, const char *key, int value, int lo, int hi, const char *fmt,
                const char *note) {
    label(text, note);
    ImGui::PushID(key);
    int *drag = ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("drag"), value);
    ImGui::SliderInt("##v", drag, lo, hi, fmt);
    if (ImGui::IsItemDeactivatedAfterEdit()) cfg_write(section, key, std::to_string(*drag));
    if (!ImGui::IsItemActive()) *drag = value;
    ImGui::PopID();
}

void heading(const char *text) {
    ImGui::Dummy(ImVec2(0, 10 * g_scale));
    ImGui::TextColored(col4(LOOK_HEADING), "%s", text);
    ImGui::Separator();
}

