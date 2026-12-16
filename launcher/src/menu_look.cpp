// menu_look.h, from mkw-recomp's runtime/ui/menu/menu_look.cpp (MIT, same author). The launcher's letters are Bubblegum
// Sans, the free font closest to the game's own menu font (narrow, rounded, hand-drawn; the game's is Nintendo's and
// stays on the disc). It covers Latin-1, quotes and dashes; behind it, as in mkw-recomp, Roboto Medium for the rest of
// Latin, Vietnamese and Cyrillic, Noto Sans Arabic and Hindi's syllables (tools/i18n/fonts.py makes the three in the
// build), and the system's CJK or Thai font (plat_font_path).
#include "menu_look.h"

#include <string.h>

#include "shim/launcher_plat.h"
#include "shim/rt_log.h"
#include "ui_bidi.h"
#include "ui_text.h"

// Bubblegum Sans (SIL OFL 1.1, third_party/fonts/LICENSE-BubblegumSans.txt), fetched by CMakeLists.txt at a pinned
// commit of google/fonts and checked by its hash; the others (third_party/fonts/LICENSE-*.txt) made by fonts.py. The
// LAUNCHER_*_TTF macros are their paths in the build folder.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"   // #embed in C++
static const unsigned char bubblegum_ttf[] = {
#embed LAUNCHER_FONT_TTF
};
static const unsigned char roboto_ttf[] = {
#embed LAUNCHER_ROBOTO_TTF
};
// Noto Sans Arabic Medium cut to the joined letters the Arabic catalog is written with (tools/i18n/arabic_font.py);
// merged into every atlas, as the language list names Arabic in its own script.
static const unsigned char arabic_ttf[] = {
#embed LAUNCHER_ARABIC_TTF
};
// Hindi's syllables, each one glyph at a private-use code point (tools/i18n/devanagari_font.py): ImGui cannot shape
// Devanagari, so the Hindi catalog is written with them (tools/i18n/devanagari.py).
static const unsigned char devanagari_ttf[] = {
#embed LAUNCHER_DEVANAGARI_TTF
};
#pragma clang diagnostic pop
static_assert(sizeof bubblegum_ttf > 30000, "BubblegumSans-Regular.ttf not embedded");
static_assert(sizeof roboto_ttf > 50000, "Roboto-Medium.ttf not embedded");
static_assert(sizeof arabic_ttf > 10000, "NotoSansArabic-Medium.ttf not embedded");
static_assert(sizeof devanagari_ttf > 1000, "NotoSansDevanagari-Syllables-Medium.ttf not embedded");
// Bubblegum's letters are narrow with a small x-height: the sizes below were tuned for Roboto, which reads as large at
// 1/1.15 of the size.
static constexpr float kBubblegumScale = 1.15f;
static constexpr float kArabicScale = 1.8f, kDevanagariScale = 1.35f, kScriptDrop = 0.04f;
// The system's CJK and Thai fonts beside Bubblegum, measured likewise on the Settings page's screenshots
static constexpr float kCjkScale = 1.15f, kThaiScale = 1.35f;

float menu_look_scale(uint32_t h) { return (h >= 720 ? h : 720) / 1080.0f; }

// Bubblegum: Basic Latin and Latin-1, Latin Extended-A (it has a few of its letters), dashes and quotes. Roboto, merged
// under it (ImGui keeps the glyph of the first font that has it): Latin Extended-A for Polish, Turkish and Catalan,
// Vietnamese's horned O and U and its letters of Latin Extended Additional, Cyrillic, dashes and quotes.
static const ImWchar kBubblegumRanges[] = {0x0020, 0x017F, 0x2010, 0x2027, 0};
static const ImWchar kRobotoRanges[] = {0x0020, 0x017F, 0x01A0, 0x01B0, 0x0400, 0x052F, 0x1EA0, 0x1EF9, 0x2010, 0x2027, 0};
static const ImWchar kDevanagariRanges[] = {0xF100, 0xF7FF, 0};
static const ImWchar kArabicRanges[] = {0x060C, 0x060C, 0x061B, 0x061B, 0x061F, 0x061F, 0x0640, 0x0640,
                                        0x066A, 0x066A, 0xFE70, 0xFEFC, 0};
static const struct {
    const char *lang;
    UiTextId name;
} kCjk[] = {
    {"ja", UI_MENU_LANGNAME_JA}, {"ko", UI_MENU_LANGNAME_KO}, {"zh-Hans", UI_MENU_LANGNAME_ZH_HANS},
    {"zh-Hant", UI_MENU_LANGNAME_ZH_HANT}, {"th", UI_MENU_LANGNAME_TH},
};

static const char *g_font_lang;                                   // the menu language the atlas was built for
static ImVector<ImWchar> g_ranges[sizeof kCjk / sizeof *kCjk];   // read when the texture is built, after this returns

// One size: Bubblegum, then Roboto, Arabic and Hindi merged (the atlas does not own the embedded data). Noto Sans
// Arabic's em holds its tall ascenders and deep tails, so at Roboto's size its letters looked a third smaller than the
// Latin beside them (mkw-recomp drew them 1.3 times larger, beside Roboto); beside Bubblegum's bolder, larger letters
// they still did: kArabicScale and kDevanagariScale, lowered a little for the ascent that adds.
// Then the system font of each CJK or Thai language: the whole catalog's glyphs for the menu language, only its name
// in the language list for the others (cjk: whether to read them; the sizes after the first reuse their ranges).
static ImFont *add_font(float px, bool first) {
    ImFontAtlas *fa = ImGui::GetIO().Fonts;
    ImFontConfig fc;
    fc.FontDataOwnedByAtlas = false;
    ImFont *font = fa->AddFontFromMemoryTTF((void *)bubblegum_ttf, (int)sizeof bubblegum_ttf, kBubblegumScale * px,
                                            &fc, kBubblegumRanges);
    ImFontConfig mc;
    mc.MergeMode = true;
    mc.FontDataOwnedByAtlas = false;
    fa->AddFontFromMemoryTTF((void *)roboto_ttf, (int)sizeof roboto_ttf, px, &mc, kRobotoRanges);
    mc.GlyphOffset.y = kScriptDrop * px;
    fa->AddFontFromMemoryTTF((void *)arabic_ttf, (int)sizeof arabic_ttf, kArabicScale * px, &mc, kArabicRanges);
    fa->AddFontFromMemoryTTF((void *)devanagari_ttf, (int)sizeof devanagari_ttf, kDevanagariScale * px, &mc,
                             kDevanagariRanges);
    int merged = 0;
    for (size_t i = 0; i < sizeof kCjk / sizeof *kCjk; i++) {
        char path[PLAT_PATH_MAX];
        uint64_t size = 0;
        uint8_t *data;
        if (first) {
            g_ranges[i].clear();
            ImFontGlyphRangesBuilder b;
            b.AddText(ui_text_in("en", kCjk[i].name));
            if (!strcmp(kCjk[i].lang, g_font_lang))
                for (int id = 0; id < UI_TEXT_COUNT; id++) b.AddText(ui_text_in(g_font_lang, (UiTextId)id));
            b.BuildRanges(&g_ranges[i]);
        } else if (strcmp(kCjk[i].lang, g_font_lang)) {
            continue;   // the other sizes (titles) show no language list
        }
        if (!plat_font_path(kCjk[i].lang, path, sizeof path) || !(data = plat_file_read(path, &size))) continue;
        ImFontConfig cc;
        cc.MergeMode = true;   // the atlas frees data (IM_FREE is free by default)
        const float scale = strcmp(kCjk[i].lang, "th") ? kCjkScale : kThaiScale;
        fa->AddFontFromMemoryTTF(data, (int)size, scale * px, &cc, g_ranges[i].Data);
        merged++;
    }
    if (first)
        rt_log("menu: font atlas at %.1f px for menu language %s, CJK and Thai glyphs from %d of %d system fonts", px,
               g_font_lang, merged, (int)(sizeof kCjk / sizeof *kCjk));
    return font;
}

int menu_look_fonts_stale(void) { return g_font_lang != menu_lang(); }

void menu_look_fonts(float scale) {
    g_font_lang = menu_lang();
    ImGui::GetIO().Fonts->Clear();
    ui_bidi_install();
    add_font(26.0f * scale, true);
}

ImFont *menu_look_font_at(float px) { return add_font(px, false); }
