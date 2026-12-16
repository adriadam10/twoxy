// launcher_plat.h on std::filesystem and SDL3.
#include "shim/launcher_plat.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <filesystem>
#include <string>
#include <system_error>

bool plat_file_exists(const char *path) {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::path(reinterpret_cast<const char8_t *>(path)), ec);
}

bool plat_exe_dir(char *out, size_t size) {
    const char *base = SDL_GetBasePath();   // owned by SDL, ends with the separator
    if (!base) return false;
    size_t n = strlen(base);
    while (n > 1 && (base[n - 1] == '/' || base[n - 1] == '\\')) n--;
    if (n + 1 > size) return false;
    memcpy(out, base, n);
    out[n] = 0;
    return true;
}

uint8_t *plat_file_read(const char *path, uint64_t *size) {
    size_t n = 0;
    void *data = SDL_LoadFile(path, &n);   // SDL_free and free are the same allocator unless SDL's is replaced
    if (!data) return nullptr;
    uint8_t *copy = (uint8_t *)malloc(n ? n : 1);
    if (copy) memcpy(copy, data, n);
    SDL_free(data);
    *size = n;
    return copy;
}

// mkw-recomp's linux_sys.c and win32_sys.c plat_font_path (MIT, Copyright (c) 2026 Adrià), in one: the first system
// font of each list that exists.
bool plat_font_path(const char *lang, char *out, size_t size) {
    struct Fonts {
        const char *lang;
        const char *files[5];
    };
#ifdef _WIN32
    const char *windir = getenv("WINDIR");
    const std::string dir = std::string(windir && *windir ? windir : "C:\\Windows") + "\\Fonts\\";
    static const Fonts kFonts[] = {
        {"ja", {"YuGothM.ttc", "meiryo.ttc", "msgothic.ttc"}},
        {"ko", {"malgun.ttf", "gulim.ttc"}},
        {"zh-Hans", {"msyh.ttc", "simsun.ttc"}},
        {"zh-Hant", {"msjh.ttc", "mingliu.ttc"}},
        {"th", {"LeelawUI.ttf", "tahoma.ttf"}},
    };
#else
    const std::string dir = "/usr/share/fonts/";
#define CJK {"noto-cjk/NotoSansCJK-Regular.ttc", "opentype/noto/NotoSansCJK-Regular.ttc", \
             "google-noto-cjk/NotoSansCJK-Regular.ttc", "noto/NotoSansCJK-Regular.ttc", \
             "truetype/noto/NotoSansCJK-Regular.ttc"}
    // Thai is not in the CJK collection: Noto Sans Thai (the static font or the variable one)
    static const Fonts kFonts[] = {
        {"ja", CJK}, {"ko", CJK}, {"zh-Hans", CJK}, {"zh-Hant", CJK},
        {"th", {"noto/NotoSansThai-Regular.ttf", "noto/NotoSansThai[wdth,wght].ttf",
                "truetype/noto/NotoSansThai-Regular.ttf", "google-noto/NotoSansThai-Regular.ttf",
                "opentype/noto/NotoSansThai-Regular.otf"}},
    };
#undef CJK
#endif
    for (const Fonts &f : kFonts) {
        if (strcmp(f.lang, lang)) continue;
        for (const char *file : f.files) {
            if (!file) break;
            const std::string path = dir + file;
            if (plat_file_exists(path.c_str())) return snprintf(out, size, "%s", path.c_str()) < (int)size;
        }
    }
    return false;
}
