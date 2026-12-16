// What the copied sources asked of mkw-recomp's platform/platform.h, on std::filesystem and SDL3: grows as each page
// comes in (launcher/README.md).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define PLAT_PATH_MAX 1024

bool plat_file_exists(const char *path);   // a file or a folder
// The folder of the running program (no trailing separator); false when SDL cannot tell.
bool plat_exe_dir(char *out, size_t size);
// The whole file in a malloc'd buffer the caller frees, its length in *size; nullptr when it cannot be read.
uint8_t *plat_file_read(const char *path, uint64_t *size);
// A system font with the glyphs of a CJK or Thai catalog language ("ja", "ko", "zh-Hans", "zh-Hant", "th") into out;
// false when there is none (that language's text shows boxes).
bool plat_font_path(const char *lang, char *out, size_t size);
