// launcher_text.h: the English table.
#include "shim/launcher_text.h"

static const char *const kEnglish[UI_TEXT_COUNT] = {
    /* UI_LAUNCH_PLAY */ "Play",
    /* UI_LAUNCH_TITLE */ "Super Mario Galaxy 2",
    /* UI_LAUNCH_NO_GAME */ "The game is not set up yet.",
    /* UI_LAUNCH_SETTINGS */ "Settings",
    /* UI_LAUNCH_BACK */ "Back",
    /* UI_LAUNCH_MODS */ "Mods",
};

const char *menu_text(UiTextId id) { return id >= 0 && id < UI_TEXT_COUNT ? kEnglish[id] : "?"; }

const char *menu_lang(void) { return "en"; }
