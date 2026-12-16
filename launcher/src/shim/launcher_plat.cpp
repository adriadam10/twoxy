// launcher_plat.h on std::filesystem and SDL3.
#include "shim/launcher_plat.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <filesystem>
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
