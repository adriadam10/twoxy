// The Python tools the launcher runs (tools/mod/gamebanana.py, import.py) and the Python that runs them
// (launcher_tool.cpp).
#pragma once

#include <string>

// The launcher's folder, once at start (main.cpp), for the tools to be found from.
void tool_set_exe_dir(const char *exe_dir);

// rel: a tool under tools/ ("mod/import.py"). A package's own Python and copy (setup/python, setup/src/tools beside
// the launcher), else a source checkout's (the launcher in build/launcher: tools/ two folders up, python3 or python
// from PATH). False when either is missing.
bool tool_find(const char *rel, std::string &python, std::string &script);
