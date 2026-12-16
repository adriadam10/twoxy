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
    UI_GB_BY,
    UI_GB_CONFIRM,
    UI_GB_ERROR,
    UI_GB_INSTALL,
    UI_GB_LICENSE,
    UI_GB_LOADING,
    UI_GB_MATURE,
    UI_GB_MATURE_OBFUSCATE,
    UI_GB_MATURE_SHOW,
    UI_GB_NONE,
    UI_GB_NOTE,
    UI_GB_OPEN,
    UI_GB_PAGE,
    UI_GB_RATED,
    UI_GB_SEARCH,
    UI_GB_SORT_DOWNLOADS,
    UI_GB_SORT_LIKES,
    UI_GB_SORT_NEW,
    UI_GB_UNSAFE,
    UI_MOD_OK,
    UI_TEXT_COUNT,
};

const char *menu_text(UiTextId id);
const char *menu_lang(void);   // the menu language, "en"
