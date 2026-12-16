#pragma once

// The machine a log was written on (system_info.cpp): "[runtime] ..." lines with the build's commit, the OS, the CPU,
// its threads and the RAM, for the head of the log.

#include <string>

std::string SystemInfoLines();
