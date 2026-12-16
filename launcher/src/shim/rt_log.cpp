// rt_log.h: each line with its time since the start, to stderr and to the log file.
#include "shim/rt_log.h"

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>

static FILE *g_file;

bool rt_log_open(const char *path) {
    g_file = fopen(path, "a");
    return g_file != nullptr;
}

extern "C" void rt_log(const char *fmt, ...) {
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    const double secs = (double)SDL_GetTicks() / 1000.0;
    fprintf(stderr, "[%8.3f] %s\n", secs, line);
    if (g_file) {
        fprintf(g_file, "[%8.3f] %s\n", secs, line);
        fflush(g_file);
    }
}
