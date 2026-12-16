// menu_look.h, from mkw-recomp's runtime/ui/menu/menu_look.cpp (MIT, same author). The launcher's letters are Bubblegum
// Sans, the free font closest to the game's own menu font (narrow, rounded, hand-drawn; the game's is Nintendo's and
// stays on the disc). It covers Latin-1, quotes and dashes: enough for the launcher's English. A font under it for the
// other scripts (mkw-recomp merged Roboto, Arabic, Devanagari and the system's CJK fonts) comes with the translations.
#include "menu_look.h"

#include "shim/launcher_text.h"
#include "shim/rt_log.h"

// Bubblegum Sans (SIL OFL 1.1, third_party/fonts/LICENSE-BubblegumSans.txt), fetched by CMakeLists.txt at a pinned
// commit of google/fonts and checked by its hash: LAUNCHER_FONT_TTF is its path in the build folder.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"   // #embed in C++
static const unsigned char bubblegum_ttf[] = {
#embed LAUNCHER_FONT_TTF
};
#pragma clang diagnostic pop
static_assert(sizeof bubblegum_ttf > 30000, "BubblegumSans-Regular.ttf not embedded");
// Bubblegum's letters are narrow with a small x-height: the sizes below were tuned for Roboto, which reads as large at
// 1/1.15 of the size.
static constexpr float kBubblegumScale = 1.15f;

float menu_look_scale(uint32_t h) { return (h >= 720 ? h : 720) / 1080.0f; }

// Basic Latin and Latin-1, Latin Extended-A (Bubblegum has a few of its letters), dashes and quotes.
static const ImWchar kRanges[] = {0x0020, 0x017F, 0x2010, 0x2027, 0};

static const char *g_font_lang;   // the menu language the atlas was built for

static ImFont *add_font(float px) {
    ImFontConfig fc;
    fc.FontDataOwnedByAtlas = false;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void *)bubblegum_ttf, (int)sizeof bubblegum_ttf,
                                                      kBubblegumScale * px, &fc, kRanges);
}

int menu_look_fonts_stale(void) { return g_font_lang != menu_lang(); }

void menu_look_fonts(float scale) {
    g_font_lang = menu_lang();
    ImGui::GetIO().Fonts->Clear();
    add_font(26.0f * scale);
    rt_log("menu: font atlas at %.1f px for menu language %s", 26.0f * scale, g_font_lang);
}

ImFont *menu_look_font_at(float px) { return add_font(px); }
