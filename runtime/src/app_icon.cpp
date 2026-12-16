// app_icon.h. Adapted from mkw-recomp's app_icon_set (tools/build/icon.py writes its C; MIT, same author), which
// draws its own icon by code; twoxy's is the logo SVG the launcher already draws.
#include "app_icon.h"

#include <cstdlib>
#include <cstring>

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-compare"   // nanosvg's own, unchanged (runtime/third_party/README.md)
#include "../third_party/nanosvg/nanosvg.h"
#include "../third_party/nanosvg/nanosvgrast.h"
#pragma clang diagnostic pop

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"   // #embed in C++
extern const char kAppLogoSvg[] = {
#embed "../../docs/images/logo.svg"
    , 0};
#pragma clang diagnostic pop

SDL_Surface *SvgSurface(const char *svg, int px) {
    char *text = strdup(svg);   // nsvgParse writes into its input
    NSVGimage *img = text ? nsvgParse(text, "px", 96) : nullptr;
    free(text);
    NSVGrasterizer *rast = img && img->width > 0 ? nsvgCreateRasterizer() : nullptr;
    SDL_Surface *s = rast ? SDL_CreateSurface(px, px, SDL_PIXELFORMAT_ABGR8888) : nullptr;
    if (s) nsvgRasterize(rast, img, 0, 0, px / img->width, static_cast<unsigned char *>(s->pixels), px, px, s->pitch);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(img);
    return s;
}

bool AppIconSet(SDL_Window *window) {
    SDL_Surface *s = window ? SvgSurface(kAppLogoSvg, 128) : nullptr;
    const bool ok = s && SDL_SetWindowIcon(window, s);
    SDL_DestroySurface(s);
    return ok;
}
