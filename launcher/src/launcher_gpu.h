// The graphics card the game would use (launcher_gpu.cpp): `WiiCompiled --gpu-report` (runtime/src/gpu_report.cpp)
// asked once at start on a thread of its own, so the main page warns before Play when no graphics card here can run
// the game (its window would close at once) and the Advanced tab says which one it takes. Adapted from mkw-recomp's
// launcher GPU check (ui/launcher/launcher.cpp list_gpus, gpu_bad, gpu_card; MIT, same author), which asks Vulkan with
// its own renderer's rules; twoxy draws through Aurora and Dawn, so it asks the game, which asks Dawn.
#pragma once

#include <string>
#include <vector>

struct GpuApi {
    std::string api;      // Config.toml's graphics_api name: "vulkan", "d3d12", "metal"
    std::string type;     // Dawn's adapter type: "DiscreteGPU", "IntegratedGPU", "CPU", "Unknown", or "none"
    std::string device;   // empty with "none"
    std::string driver;   // or, with "none", Dawn's reason
};

// game_exe: WiiCompiled's path; nothing is asked when it is empty.
void gpu_start(const char *game_exe);
// The report once the game has answered (empty before, and when it could not be run). ImGui's thread.
const std::vector<GpuApi> &gpu_report();
// A graphics card the game can draw with: an API with an adapter that is not the processor's.
bool gpu_usable(const GpuApi &g);
// The game's answer says no graphics card can run it (no answer yet says nothing).
bool gpu_bad();
