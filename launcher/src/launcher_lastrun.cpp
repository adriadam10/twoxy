// launcher_lastrun.h. The file holds two lines: the exit code and the run folder, UTF-8.
#include "launcher_lastrun.h"

#include <fstream>
#include <string>
#include <system_error>

#include "launcher_cfg.h"
#include "shim/rt_log.h"

namespace {

std::filesystem::path file() { return cfg_user_dir() / "launcher_lastrun.txt"; }

} // namespace

bool lastrun_load(LastRun &r) {
    std::ifstream in(file());
    std::string code, log;
    if (!std::getline(in, code) || code.empty()) return false;
    std::getline(in, log);
    try {
        r.code = std::stoi(code);
    } catch (...) {
        return false;
    }
    r.log = RuntimeConfigFile::PathFromUtf8(log);
    rt_log("launcher: last run ended with code %d (%s)", r.code, log.c_str());
    return r.code != 0;
}

void lastrun_save(int code, const std::filesystem::path &log) {
    if (code == 0) {
        lastrun_dismiss();
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(cfg_user_dir(), ec);   // the shared UserData before the game's first run
    std::ofstream out(file(), std::ios::trunc);
    out << code << "\n" << RuntimeConfigFile::PathToUtf8(log) << "\n";
    if (!out) rt_log("launcher: could not write %s", RuntimeConfigFile::PathToUtf8(file()).c_str());
}

void lastrun_dismiss() {
    std::error_code ec;
    std::filesystem::remove(file(), ec);
}
