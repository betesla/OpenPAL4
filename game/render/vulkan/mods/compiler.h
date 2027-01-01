#pragma once
#include "graph.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::vkmods {
enum class Phase {surface,lighting,grade};
struct Module {
    std::string owner,key,source;
    Phase phase{};
    std::vector<std::string> before,after,reads,writes;
    std::string capability;
    bool required{};
};
Module ReadModule(std::string_view owner,std::string_view resource,std::string_view source);
struct Parameters {
    float detail{.55f},wetness{.65f},grade{.5f};
};
std::int32_t PackFlags(bool lightmap,Parameters values);
struct Options {
    std::filesystem::path cache;
    std::set<std::string> capabilities{"fragment","derivatives","lightmap"};
    std::string lighting; // empty unless the player chose one of several replacements
    std::string target{"vk1.0/atomic-v1/rgba8/1x"};
};
struct Program {
    std::vector<std::uint32_t> words;
    std::vector<std::string> order,disabled,origins;
    std::string source,key;
    std::filesystem::path cachePath;
    Plan plan;
    bool cacheHit{},cacheRecovered{};
    double compileMs{};
};
// No glslc invocation. This entry point runs shaderc in the current process;
// only validated fragment programs matching the existing atomic ABI may leave.
Program Compile(const std::vector<Module>&,const Options& options={},const Graph& graph=LegacyForward());
void ValidateAtomic(std::span<const std::uint32_t> words);

// Owner publishes a device-specific candidate only after its install callback
// has prepared all resources. Previously borrowed programs remain immutable.
class LiveProgram final {
public:
    void Stage(const std::vector<Module>&,const Options&,const Graph& graph=LegacyForward());
    bool AtFrame(std::uint64_t frame,const std::function<bool(const Program&)>& install);
    std::shared_ptr<const Program> Active() const noexcept {return active_;}
private:
    std::shared_ptr<const Program> active_,candidate_;
    std::uint64_t frame_{};
};
} // namespace pal4::vkmods
