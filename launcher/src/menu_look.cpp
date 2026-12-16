// menu_look.h, from mkw-recomp's runtime/ui/menu/menu_look.cpp (MIT, same author): Roboto only, as the launcher is in
// English for now; the Arabic, Devanagari and CJK merges come back with the translations.
#include "menu_look.h"

#include <string.h>

#include "shim/launcher_text.h"
#include "shim/rt_log.h"

// Roboto Medium (Apache-2.0, third_party/fonts/LICENSE-Roboto.txt) with Latin and Cyrillic glyphs.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"   // #embed in C++
// The path is relative to this file: #embed does not search the -I directories.
static const unsigned char roboto_ttf[] = {
#embed "../third_party/fonts/Roboto-Medium.ttf"
};
#pragma clang diagnostic pop
static_assert(sizeof roboto_ttf > 100000, "Roboto-Medium.ttf not embedded");

float menu_look_scale(uint32_t h) { return (h >= 720 ? h : 720) / 1080.0f; }

// Latin with Latin Extended-A, Vietnamese's horned O and U and its letters of Latin Extended Additional, Cyrillic,
// dashes and quotes, at 26 px per 1080 lines.
static const ImWchar kRanges[] = {0x0020, 0x017F, 0x01A0, 0x01B0, 0x0400, 0x052F, 0x1EA0, 0x1EF9, 0x2010, 0x2027, 0};

static const char *g_font_lang;   // the menu language the atlas was built for

int menu_look_fonts_stale(void) { return g_font_lang != menu_lang(); }

void menu_look_fonts(float scale) {
    g_font_lang = menu_lang();
    ImFontAtlas *fa = ImGui::GetIO().Fonts;
    fa->Clear();
    ImFontConfig fc;
    fc.FontDataOwnedByAtlas = false;
    fa->AddFontFromMemoryTTF((void *)roboto_ttf, (int)sizeof roboto_ttf, 26.0f * scale, &fc, kRanges);
    rt_log("menu: font atlas at %.1f px for menu language %s", 26.0f * scale, g_font_lang);
}

ImFont *menu_look_font_at(float px) {
    ImFontConfig fc;
    fc.FontDataOwnedByAtlas = false;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void *)roboto_ttf, (int)sizeof roboto_ttf, px, &fc, kRanges);
}
