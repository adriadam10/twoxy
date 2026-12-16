// The launcher's words (mkw-recomp's ui_text.h): an id per string and its English text. Only English for now; the
// ids grow as each page comes in (launcher/README.md).
#pragma once

enum UiTextId {
    UI_LAUNCH_PLAY,
    UI_LAUNCH_TITLE,
    UI_LAUNCH_NO_GAME,
    UI_LAUNCH_SETTINGS,
    UI_LAUNCH_BACK,
    UI_LAUNCH_MODS,
    UI_TEXT_COUNT,
};

const char *menu_text(UiTextId id);
const char *menu_lang(void);   // the menu language, "en"
