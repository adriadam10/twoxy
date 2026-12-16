// gpu_report.h. Each line: "gpu\t<api>\t<adapter type>\t<device>\t<driver>", the api as Config.toml's graphics_api
// names it and the type as Dawn's wgpu::AdapterType ("DiscreteGPU", "IntegratedGPU", "CPU", "Unknown"), or
// "gpu\t<api>\tnone\t\t<Dawn's message>" when that API finds no adapter. The request is Aurora's own
// (third_party/aurora/lib/webgpu/gpu.cpp initialize: Compatibility feature level, HighPerformance), without the
// window's surface: there is no window yet. A CPU adapter is listed as such; Aurora ignores it unless allowed, so the
// launcher counts it as no GPU.
#include "gpu_report.h"

#include <cstdio>
#include <string>
#include <string_view>

#include <webgpu/webgpu_cpp.h>

namespace {

struct Api {
    const char* name;   // Config.toml's graphics_api
    wgpu::BackendType backend;
};

// The APIs of the launcher's Advanced tab and of main.cpp's kGraphicsBackends, in Aurora's automatic order
// (aurora.cpp PreferredBackendOrder).
#if defined(_WIN32)
constexpr Api kApis[] = {{"d3d12", wgpu::BackendType::D3D12}, {"vulkan", wgpu::BackendType::Vulkan}};
#elif defined(__APPLE__)
constexpr Api kApis[] = {{"metal", wgpu::BackendType::Metal}};
#else
constexpr Api kApis[] = {{"vulkan", wgpu::BackendType::Vulkan}};
#endif

// One line's text field: no tabs or line breaks inside.
std::string Field(wgpu::StringView s) {
    std::string out = s.IsUndefined() ? std::string() : std::string(std::string_view(s));
    for (char& c : out)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return out;
}

const char* TypeName(wgpu::AdapterType t) {
    switch (t) {
    case wgpu::AdapterType::DiscreteGPU: return "DiscreteGPU";
    case wgpu::AdapterType::IntegratedGPU: return "IntegratedGPU";
    case wgpu::AdapterType::CPU: return "CPU";
    default: return "Unknown";
    }
}

} // namespace

int GpuReportMain() {
    const wgpu::InstanceFeatureName features[] = {wgpu::InstanceFeatureName::TimedWaitAny};
    const wgpu::InstanceDescriptor desc{.requiredFeatureCount = 1, .requiredFeatures = features};
    wgpu::Instance instance = wgpu::CreateInstance(&desc);
    for (const Api& api : kApis) {
        if (!instance) {
            std::printf("gpu\t%s\tnone\t\tno WebGPU instance\n", api.name);
            continue;
        }
        const wgpu::RequestAdapterOptions options{
            .featureLevel = wgpu::FeatureLevel::Compatibility,
            .powerPreference = wgpu::PowerPreference::HighPerformance,
            .backendType = api.backend,
        };
        wgpu::Adapter adapter;
        std::string message = "no adapter";
        const wgpu::Future future = instance.RequestAdapter(
            &options, wgpu::CallbackMode::WaitAnyOnly,
            [&](wgpu::RequestAdapterStatus status, wgpu::Adapter result, wgpu::StringView text) {
                if (status == wgpu::RequestAdapterStatus::Success) adapter = std::move(result);
                else message = Field(text);
            });
        if (instance.WaitAny(future, 5'000'000'000ull) != wgpu::WaitStatus::Success) message = "timed out";
        if (!adapter) {
            std::printf("gpu\t%s\tnone\t\t%s\n", api.name, message.c_str());
            continue;
        }
        wgpu::AdapterInfo info;
        adapter.GetInfo(&info);
        std::printf("gpu\t%s\t%s\t%s\t%s\n", api.name, TypeName(info.adapterType), Field(info.device).c_str(),
                    Field(info.description).c_str());
    }
    std::fflush(stdout);
    return 0;
}
