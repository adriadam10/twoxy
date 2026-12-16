// The launcher's log (rt_log.cpp): a line to stderr and to the file rt_log_open gave, the name mkw-recomp's runtime
// uses so the copied sources keep their calls.
#pragma once

extern "C" void rt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
// Lines from now on also go to path (appended); false when it cannot be opened (stderr only).
bool rt_log_open(const char *path);
