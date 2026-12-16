// How the last game the launcher started ended (launcher_lastrun.cpp), kept in UserData/launcher_lastrun.txt so the
// main page still says it, with that run's log one click away, after the launcher was closed and opened again.
// Adapted from mkw-recomp's launcher_lastrun (MIT, same author), which also matches the log against the known errors
// its issue bot answers; twoxy has no such list yet, so only the end is kept. Only the launcher's own runs: a boot test
// killed at its time limit (tools/runner/launch.py) is not a player's error. ImGui's thread.
#pragma once

#include <filesystem>

struct LastRun {
    int code = 0;                // the game's exit code, never 0 here
    std::filesystem::path log;   // its run folder in UserData/Logs, or empty
};

// The last run when it ended with an error the player has not closed yet.
bool lastrun_load(LastRun &r);
// A run's end: a clean one (code 0) forgets the last error; another one is kept with its log folder.
void lastrun_save(int code, const std::filesystem::path &log);
// The player closed the note.
void lastrun_dismiss();
