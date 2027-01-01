#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pal4::vkmods {
struct Resource {
    std::string name,format;
    std::uint32_t samples{1};
    bool mainAttachment{}; // logical revision of an existing render target
};
struct Pass {
    std::string name;
    std::vector<Resource> reads,writes;
    std::vector<std::string> after;
    bool required{};
};
struct Graph {
    std::vector<Resource> external;
    std::vector<Pass> passes;
    std::vector<std::string> outputs;
};
struct Lifetime {
    Resource resource;
    std::size_t first{},last{},slot{};
};
struct Barrier {
    std::string resource,writer,reader;
};
struct Plan {
    std::vector<std::string> order;
    std::vector<Lifetime> temporaries;
    std::vector<Barrier> barriers;
    std::size_t slots{};
};
Graph LegacyForward();
Plan Schedule(const Graph&);
} // namespace pal4::vkmods
