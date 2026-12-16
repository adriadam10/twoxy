// `WiiCompiled --gpu-report` (gpu_report.cpp): the GPU the game would take for each graphics API this build offers,
// asked of Dawn as Aurora asks it, one line per API, for the launcher's GPU card (launcher/src/launcher_gpu.cpp).
#pragma once

// Writes the report to stdout and returns the process exit code (0, also when no API finds a GPU).
int GpuReportMain();
