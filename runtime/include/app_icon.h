// twoxy's logo as a picture (app_icon.cpp): docs/images/logo.svg, embedded as text and rasterised by nanosvg, for the
// window icon of the game and of the launcher (launcher/src/main.cpp, which also draws its marks with SvgSurface).
// Wayland compositors with xdg_toplevel_icon (KWin) and Windows show it in the taskbar and the title bar.
#pragma once

#include <SDL3/SDL.h>

// docs/images/logo.svg's text, NUL-terminated.
extern const char kAppLogoSvg[];

// svg (SVG text, not changed) drawn into a new px x px RGBA surface, or nullptr. The caller destroys it.
SDL_Surface *SvgSurface(const char *svg, int px);

// The logo at 128 px as window's icon (SDL scales it for each place it shows).
// False (SDL_GetError says why) when the window system takes no icon: a Wayland compositor without xdg_toplevel_icon.
bool AppIconSet(SDL_Window *window);
