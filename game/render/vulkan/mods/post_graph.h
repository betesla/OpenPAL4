#pragma once
#include "graph.h"
#include <array>
#include <memory>

namespace pal4::vkmods {
struct PostSource {
    std::string key,owner,glsl;
};
struct PostPass {
    std::string id,origin;
    std::vector<std::uint32_t> fragment;
    std::vector<std::size_t> inputs;
    std::size_t output{}; // 0 is scene; composite writes directly to the acquired image
    std::array<float,4> parameters{};
};
struct PostGraph {
    Plan plan;
    std::vector<std::uint32_t> vertex;
    std::vector<PostPass> passes;
    std::vector<std::string> formats; // scene then allocated temporary slots
};
struct PostStatus {
    std::uint64_t revision{},frames{},bytes{};
    std::vector<std::string> origins;
    std::string error;
};
std::shared_ptr<const PostGraph> CompilePostGraph(std::vector<PostSource> sources);
// No borrowed game or GPU pointers in published state. Device consumes at
// endFrame before the first capture or presentation.
void PublishPostGraph(std::shared_ptr<const PostGraph> graph);
const PostStatus& PostGraphStatus() noexcept;
namespace detail {
struct PostRequest {std::shared_ptr<const PostGraph> graph;PostStatus status;};
PostRequest PreparePostRequest(std::shared_ptr<const PostGraph> graph);
PostRequest& CurrentPostRequest() noexcept;
}
}
