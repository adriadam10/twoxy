// The machine a log was written on (system_info.h), for the head of every log so a player's report carries it: the
// build, the OS and its version, the CPU's name, cores and RAM. The GPU and its driver follow from Aurora's own
// "Graphics adapter information" lines.
#include "system_info.h"

#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_platform.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif
#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

#ifndef TWOXY_COMMIT
#define TWOXY_COMMIT "unknown"
#endif

namespace {

std::string CpuName() {
#if defined(__x86_64__) || defined(__i386__)
    unsigned regs[12] = {};
    if (__get_cpuid_max(0x80000000u, nullptr) >= 0x80000004u) {
        for (unsigned i = 0; i < 3; ++i) {
            __get_cpuid(0x80000002u + i, &regs[i * 4], &regs[i * 4 + 1], &regs[i * 4 + 2], &regs[i * 4 + 3]);
        }
        char name[49] = {};
        std::memcpy(name, regs, 48);
        std::string s(name);
        const size_t b = s.find_first_not_of(' '), e = s.find_last_not_of(' ');
        if (b != std::string::npos) return s.substr(b, e - b + 1);
    }
#endif
#if defined(__linux__)
    std::ifstream in("/proc/cpuinfo");
    for (std::string line; std::getline(in, line);) {   // ARM: no brand string, the model the kernel names
        if (line.rfind("model name", 0) == 0 || line.rfind("Model", 0) == 0) {
            const size_t colon = line.find(':');
            if (colon != std::string::npos) return line.substr(colon + 2);
        }
    }
#endif
    return "unknown";
}

std::string OsName() {
#if defined(_WIN32)
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof v;
    // RtlGetVersion tells the truth where GetVersionEx answers what the manifest allows
    if (auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        fn && fn(&v) == 0) {
        char text[64];
        std::snprintf(text, sizeof text, "Windows %lu.%lu build %lu", v.dwMajorVersion, v.dwMinorVersion,
                      v.dwBuildNumber);
        return text;
    }
    return "Windows";
#else
    std::string name = SDL_GetPlatform();
    std::ifstream in("/etc/os-release");
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("PRETTY_NAME=", 0) == 0) {
            name = line.substr(12);
            if (name.size() >= 2 && name.front() == '"') name = name.substr(1, name.size() - 2);
        }
    }
    utsname u{};
    if (uname(&u) == 0) name += std::string(", kernel ") + u.release + " " + u.machine;
    return name;
#endif
}

} // namespace

std::string SystemInfoLines() {
    return std::string("[runtime] twoxy ") + TWOXY_COMMIT + "\n[runtime] OS: " + OsName() + "\n[runtime] CPU: " +
           CpuName() + ", " + std::to_string(SDL_GetNumLogicalCPUCores()) + " threads, RAM " +
           std::to_string(SDL_GetSystemRAM()) + " MiB\n";
}
