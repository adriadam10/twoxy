// The launcher's catalog (ui_text.h), from mkw-recomp's runtime/gfx/nvn/host/ui_text.c (MIT, Copyright (c) 2026 Adrià):
// one generated array per language, indexed by UiTextId; a missing entry falls back to English. The language is
// Config.toml's [launcher] language, resolved by runtime/include/ui_language.h as the game resolves it.
#include "ui_text.h"

#include <stdlib.h>
#include <string.h>

#include <string>

#include "launcher_cfg.h"
#include "ui_language.h"
#include "ui_text_cat.h"

namespace {

struct Row {
    const char *lang;
    const char *const *text;
};

// UiLanguage::kCatalog's order, English first
const Row kRows[] = {
    {"en", text_en}, {"ja", text_ja}, {"fr", text_fr}, {"de", text_de}, {"it", text_it}, {"es", text_es},
    {"nl", text_nl}, {"pt", text_pt}, {"pt-BR", text_pt_br}, {"ru", text_ru}, {"zh-Hans", text_zh_hans},
    {"zh-Hant", text_zh_hant}, {"ko", text_ko}, {"es-419", text_es_419}, {"ca", text_ca}, {"gl", text_gl},
    {"eu", text_eu}, {"pl", text_pl}, {"tr", text_tr}, {"uk", text_uk}, {"th", text_th}, {"vi", text_vi},
    {"id", text_id}, {"ar", text_ar}, {"hi", text_hi},
};
static_assert(sizeof kRows / sizeof *kRows == sizeof UiLanguage::kCatalog / sizeof *UiLanguage::kCatalog);
static_assert(UI_MENU_LANGNAME_LAST - UI_MENU_LANGNAME_FIRST + 1 == sizeof kRows / sizeof *kRows);

const Row *find_row(const char *lang) {
    for (const Row &r : kRows)
        if (!strcmp(r.lang, lang)) return &r;
    return nullptr;
}

}   // namespace

// The language a missing text is taken from before English: Spain's Spanish falls back to the USA's (the disc's own
// Spanish, Adrià 16/12/2026), then English.
static const char *fallback_of(const char *lang) { return !strcmp(lang, "es") ? "es-419" : nullptr; }

const char *ui_text_in(const char *lang, UiTextId id) {
    if ((unsigned)id >= UI_TEXT_COUNT) return "";
    for (const char *l = lang; l; l = fallback_of(l)) {
        const Row *r = find_row(l);
        if (r && r->text[id] && *r->text[id]) return r->text[id];
    }
    return kRows[0].text[id];
}

// The row's own string, so a caller may compare languages by pointer (menu_look_fonts_stale); resolved again only
// when the setting changes. (test) TWOXY_LAUNCHER_LANG=<catalog language> stands for the setting. ImGui's thread.
const char *menu_lang(void) {
    static std::string seen = "\x01";
    static const char *lang = "en";
    static const char *test = getenv("TWOXY_LAUNCHER_LANG");
    const std::string setting = test && *test ? test : cfg().launcherLanguage.value_or("");
    if (setting != seen) {
        seen = setting;
        const Row *r = find_row(UiLanguage::Launcher(setting).c_str());
        lang = r ? r->lang : "en";
    }
    return lang;
}

const char *menu_text(UiTextId id) { return ui_text_in(menu_lang(), id); }
