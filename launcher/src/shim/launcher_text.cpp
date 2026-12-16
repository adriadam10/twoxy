// launcher_text.h: the English table.
#include "shim/launcher_text.h"

static const char *const kEnglish[UI_TEXT_COUNT] = {
    /* UI_LAUNCH_PLAY */ "Play",
    /* UI_LAUNCH_TITLE */ "Super Mario Galaxy 2",
    /* UI_LAUNCH_NO_GAME */ "The game is not set up yet.",
    /* UI_LAUNCH_SETTINGS */ "Settings",
    /* UI_LAUNCH_BACK */ "Back",
    /* UI_LAUNCH_MODS */ "Mods",
    // GameBanana's tab, as mkw-recomp words it (i18n/ui/mkw.pot)
    /* UI_GB_BY */ "by %s",
    /* UI_GB_CONFIRM */ "Download %s by %s from GameBanana and install it?",
    /* UI_GB_ERROR */ "GameBanana did not answer: %s",
    /* UI_GB_INSTALL */ "Install %s",
    /* UI_GB_LICENSE */ "License: %s",
    /* UI_GB_LOADING */ "Loading...",
    /* UI_GB_MATURE */ "NSFW mods",
    /* UI_GB_MATURE_OBFUSCATE */ "Obfuscate",
    /* UI_GB_MATURE_SHOW */ "Show",
    /* UI_GB_NONE */ "No mods found",
    /* UI_GB_NOTE */ "Mods are made by their authors and downloaded from GameBanana when you install them. This project "
                     "is not affiliated with GameBanana or the mods' authors, and does not host, review or endorse "
                     "mods. Each mod has its own license.",
    /* UI_GB_OPEN */ "Open its GameBanana page",
    /* UI_GB_PAGE */ "Page %d of %d",
    /* UI_GB_RATED */ "Content rating: %s",
    /* UI_GB_SEARCH */ "Search",
    /* UI_GB_SORT_DOWNLOADS */ "Most downloaded",
    /* UI_GB_SORT_LIKES */ "Most liked",
    /* UI_GB_SORT_NEW */ "Newest",
    /* UI_GB_UNSAFE */ "Not offered: GameBanana's virus scan has not marked this file clean",
    /* UI_MOD_OK */ "OK",
};

const char *menu_text(UiTextId id) { return id >= 0 && id < UI_TEXT_COUNT ? kEnglish[id] : "?"; }

const char *menu_lang(void) { return "en"; }
