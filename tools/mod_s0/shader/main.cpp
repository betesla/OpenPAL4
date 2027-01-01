#include "gpu.h"
#include "compose.h"
#include "reference.h"
#include <shaderc/shaderc.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Words = std::vector<uint32_t>;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
uint64_t peakProcessBytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    require(GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)), "memory query failed");
    return counters.PeakWorkingSetSize;
#else
    rusage counters{};
    require(getrusage(RUSAGE_SELF, &counters) == 0, "memory query failed");
#ifdef __APPLE__
    return counters.ru_maxrss;
#else
    return uint64_t(counters.ru_maxrss) * 1024;
#endif
#endif
}

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.good(), "cannot open " + path.string());
    std::string text{std::istreambuf_iterator<char>(file), {}};
    require(!text.empty(), "empty " + path.string());
    return text;
}
void write(const fs::path& path, std::string_view bytes) {
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(bytes.data(), bytes.size());
    file.close();
}
// Human-readable trace ID only. The cache compares the full source.
std::string traceId(std::string_view bytes) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : bytes) hash = (hash ^ c) * 1099511628211ull;
    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << hash;
    return out.str();
}


struct Demo {
    fs::path out;
    Gpu gpu;
    shaderc::Compiler compiler;
    std::map<std::string, Words> cache;
    std::ostringstream draws;
    unsigned frame{};
    std::string active;
    std::string dry, wet;

    void run(const std::string& label, const std::string& src, unsigned level,
             bool expectHit = false, bool expectError = false) {
        write(out / (label + ".comp"), src);
        const auto start = Clock::now();
        auto it = cache.find(src);
        const bool hit = it != cache.end();
        require(hit == expectHit, "unexpected application cache state");
        double compileMs = 0;
        if (!hit) {
            shaderc::CompileOptions options;
            options.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_0);
            const auto result = compiler.CompileGlslToSpv(src, shaderc_compute_shader, "surface.comp", options);
            compileMs = elapsed(start);
            const auto diagnostic = result.GetErrorMessage();
            write(out / (label + ".log"), "source 1=stone.glsl, 2=rain.glsl\n" +
                  std::string("errors=") + std::to_string(result.GetNumErrors()) + "\n" + diagnostic);
            if (expectError) {
                require(result.GetCompilationStatus() == shaderc_compilation_status_compilation_error &&
                        diagnostic.find("BROKEN_RAIN") != std::string::npos && !active.empty(),
                        "expected rain diagnostic and retained program");
            } else {
                require(result.GetCompilationStatus() == shaderc_compilation_status_success, diagnostic);
                it = cache.emplace(src, Words(result.cbegin(), result.cend())).first;
            }
        }
        if (!expectError) {
            gpu.install(it->second);
            active = src;
        }
        const double readyMs = elapsed(start);
        const auto pixels = gpu.draw(++frame);
        const double readMs = elapsed(start);
        const auto rgb = verify(pixels, level, frame);
        if (frame == 1) dry = rgb;
        if (frame == 2) {
            require(rgb != dry, "wet pass did not change image");
            wet = rgb;
        }
        if (frame == 3 || frame == 4) require(rgb == wet, "warm or retained image changed");
        if (frame == 5) require(rgb != dry && rgb != wet, "source edit had no effect");
        write(out / (label + ".ppm"), "P6\n64 64\n255\n" + rgb);
        if (frame > 1) draws << ",\n";
        draws << "    {\"case\":\"" << label << "\",\"frameTag\":" << frame
              << ",\"candidate\":\"" << traceId(src) << "\",\"active\":\"" << traceId(active)
              << "\",\"rgb\":\"" << traceId(rgb) << "\",\"cache\":\""
              << (hit ? "hit" : expectError ? "rejected" : "miss")
              << "\",\"activeSpirvBytes\":" << cache.at(active).size()*4
              << ",\"compileMs\":" << compileMs << ",\"readyOrRejectedMs\":" << readyMs
              << ",\"throughReadbackMs\":" << readMs << ",\"pixelsChecked\":" << extent*extent << "}";
    }
};
}

int main(int argc, char** argv) try {
    const auto start = Clock::now();
    require(argc == 3, "usage: mod_s0_shader SOURCE_DIR NEW_OUTPUT_DIR");
    const fs::path input = argv[1];
    Demo demo;
    require(demo.compiler.IsValid(), "shaderc initialization failed");
    demo.out = argv[2];
    require(fs::create_directories(demo.out), "use a new output directory");
    const std::string stone = read(input / "stone.glsl"), rain = read(input / "rain.glsl");
    const auto level = 5u + std::random_device{}() % 113u;
    demo.gpu.open();
    demo.run("dry", compose(stone, {}, 0), 0);
    const double firstMs = elapsed(start);
    const auto combined = compose(stone, rain, level);
    demo.run("wet", combined, level);
    demo.run("warm", combined, level, true);
    demo.run("bad", compose(stone, rain + "\n#error BROKEN_RAIN\n", level), level, false, true);
    require(demo.cache.size() == 2 && demo.active == combined, "failed update polluted the active cache");
    demo.run("edited", compose(stone, rain, level+1), level+1);
    require(demo.cache.size() == 3, "wrong final cache size");
    const auto& info = demo.gpu.info;
    std::ostringstream report;
    report << "{\n  \"result\":\"pass\",\"probe\":\"mod-s0-shader-v1\",\"device\":" << std::quoted(info.deviceName)
           << ",\"vendorId\":" << info.vendorID << ",\"deviceId\":" << info.deviceID
           << ",\"driverVersion\":" << info.driverVersion << ",\"apiVersion\":" << info.apiVersion
           << ",\n  \"compiler\":\"shaderc in-process, Vulkan 1.0\",\"wetLevel\":" << level
           << ",\"cache\":\"process-local full GLSL to SPIR-V\",\"sourceAndRgbIds\":\"FNV1a64\""
           << ",\n  \"firstVerifiedDryMs\":" << firstMs << ",\"peakProcessBytes\":" << peakProcessBytes()
           << ",\n  \"draws\":[\n" << demo.draws.str() << "\n  ]\n}\n";
    write(demo.out / "report.json", report.str());
    std::cout << report.str();
    return 0;
} catch (const std::exception& e) {
    std::cerr << "mod_s0_shader: " << e.what() << '\n';
    return 1;
}
