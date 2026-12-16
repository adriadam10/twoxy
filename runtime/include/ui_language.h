#pragma once

// Languages, shared by the launcher (its catalog: launcher/src/ui_text.cpp) and the runtime (the game's language:
// hle/sc.cpp SCGetLanguage). The launcher's language is Config.toml's [launcher] language, a catalog language, or the
// system's when unset; the game's is [game] language ("en", "fr" or "es": what the USA disc ships, LocalizeData/Us*), or
// when unset the launcher's if the disc has it, else English. Ported from mkw-recomp (runtime/platform/linux_sys.c and
// win32_sys.c plat_ui_language, runtime/gfx/nvn/host/ui_text.c system_menu_lang, runtime/sdk/ov/ov_system.c
// locale_tag; MIT, Copyright (c) 2026 Adrià).

#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UiLanguage {

// The catalog languages, English first (catalog.py LANGS).
inline constexpr const char *kCatalog[] = {"en", "ja", "fr", "de", "it", "es", "nl", "pt", "pt-BR", "ru", "zh-Hans",
                                           "zh-Hant", "ko", "es-419", "ca", "gl", "eu", "pl", "tr", "uk", "th", "vi",
                                           "id", "ar", "hi"};

// The system's UI language as a BCP-47 tag ("es-ES", "pt-BR"); "" when it says none (C, POSIX).
inline std::string SystemTag() {
#ifdef _WIN32
    wchar_t w[LOCALE_NAME_MAX_LENGTH];
    char tag[LOCALE_NAME_MAX_LENGTH];
    const int n = LCIDToLocaleName(GetUserDefaultUILanguage(), w, LOCALE_NAME_MAX_LENGTH, 0);
    if (n <= 0 || !WideCharToMultiByte(CP_UTF8, 0, w, -1, tag, sizeof tag, nullptr, nullptr)) return "";
    return tag;
#else
    const char *v = nullptr;
    for (const char *name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if ((v = std::getenv(name)) && *v) break;
    if (!v || !*v || !std::strcmp(v, "C") || !std::strncmp(v, "C.", 2) || !std::strcmp(v, "POSIX")) return "";
    std::string tag;
    for (; *v && *v != '.' && *v != '@'; v++) tag += *v == '_' ? '-' : *v;
    return tag;
#endif
}

inline bool InCatalog(std::string_view lang) {
    for (const char *l : kCatalog)
        if (lang == l) return true;
    return false;
}

// The catalog language for a system tag: Brazilian Portuguese only for Brazil, Traditional Chinese for the Hant script
// or Taiwan, Hong Kong and Macao, Latin American Spanish for any region but Spain; "" for one we have no row for.
inline std::string ForTag(std::string_view tag) {
    if (tag.size() < 2 || (tag.size() > 2 && tag[2] != '-' && tag[2] != '_')) return "";
    const std::string lang(tag.substr(0, 2));
    const std::string_view rest = tag.substr(2);
    if (lang == "pt") return rest.find("BR") != std::string_view::npos ? "pt-BR" : "pt";
    if (lang == "es") return rest.size() >= 3 && rest.substr(1, 2) != "ES" ? "es-419" : "es";
    if (lang == "zh") {
        for (const char *t : {"Hant", "TW", "HK", "MO"})
            if (rest.find(t) != std::string_view::npos) return "zh-Hant";
        return "zh-Hans";
    }
    return InCatalog(lang) ? lang : "";
}

// The launcher's language: the setting when it names a catalog language, else the system's, else English.
inline std::string Launcher(std::string_view setting) {
    if (InCatalog(setting)) return std::string(setting);
    const std::string sys = ForTag(SystemTag());
    return sys.empty() ? "en" : sys;
}

// Whether the game follows the launcher's language. Not yet: the French and Spanish files move
// HomeButtonMenuWrapperRSO off the address the translator prelinked it at (MR::receiveFile hands it the buffer the
// file loader left after them), and runtime/src/hle/os/os_rso.cpp stops the game. Until that module's translated
// code runs at any address, the game is in English whatever [game] language says; (test) TWOXY_GAME_LANGUAGE=fr or es
// still asks for another, to work on that fix.
inline constexpr bool kGameFollowsLauncher = false;

inline bool OnDisc(std::string_view lang) { return lang == "en" || lang == "fr" || lang == "es"; }

// The game's language on the USA disc: "en", "fr" or "es". setting: [game] language; launcher: [launcher] language.
inline std::string Game(std::string_view setting, std::string_view launcher) {
    if (!kGameFollowsLauncher) {
        const char *test = std::getenv("TWOXY_GAME_LANGUAGE");
        return test && OnDisc(test) ? test : "en";
    }
    if (OnDisc(setting)) return std::string(setting);
    const std::string l = Launcher(launcher);
    if (l == "fr") return "fr";
    if (l == "es" || l == "es-419" || l == "ca" || l == "gl" || l == "eu") return "es";   // as mkw-recomp's game does
    return "en";
}

// The Wii's SYSCONF language code (SCGetLanguage) for "en", "fr" or "es".
inline unsigned WiiCode(std::string_view game) { return game == "fr" ? 3u : game == "es" ? 4u : 1u; }

}   // namespace UiLanguage
