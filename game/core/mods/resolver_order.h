#pragma once

#include "mods.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace pal4::mods::ordering {

using Names = std::set<std::string>;
using Graph = std::map<std::string, Names>; // node -> required predecessors

inline std::vector<std::string> sort(const Graph& graph, const std::string& code,
                                     const std::string& field, const std::string& preferred = {}) {
    Graph outgoing;
    std::map<std::string, std::size_t> count;
    Names ready;
    for (const auto& [node, parents] : graph) {
        count[node] = parents.size();
        if (parents.empty()) ready.insert(node);
        for (const auto& parent : parents) outgoing[parent].insert(node);
    }
    std::vector<std::string> result;
    while (!ready.empty()) {
        const auto next = ready.contains(preferred) ? preferred : *ready.begin();
        ready.erase(next);
        result.push_back(next);
        for (const auto& child : outgoing[next])
            if (--count.at(child) == 0) ready.insert(child);
    }
    if (graph.size() == result.size()) return result;

    // Every unresolved node has an unresolved predecessor. Follow one until
    // it repeats and report just the closed cycle, not its dependent tail.
    const auto blocked = [&](const auto& node) { return count.at(node) != 0; };
    auto node = std::find_if(count.begin(), count.end(), [](const auto& item) {
        return item.second != 0;
    })->first;
    std::map<std::string, std::size_t> visited;
    std::vector<std::string> cycle;
    while (!visited.contains(node)) {
        visited[node] = cycle.size();
        cycle.push_back(node);
        const auto& parents = graph.at(node);
        node = *std::find_if(parents.begin(), parents.end(), blocked);
    }
    cycle.erase(cycle.begin(), cycle.begin() + visited.at(node));
    cycle.push_back(node);
    std::reverse(cycle.begin(), cycle.end());
    fail(code, node.substr(0, node.find('/')), field, "Ordering cycle", {{"cycle", cycle}});
}

inline bool would_cycle(const Graph& graph, const std::string& child, const std::string& parent) {
    Names seen;
    std::vector<std::string> queue{parent};
    while (!queue.empty()) {
        auto name = queue.back();
        queue.pop_back();
        if (name == child) return true;
        if (!seen.insert(name).second) continue;
        const auto& predecessors = graph.at(name);
        queue.insert(queue.end(), predecessors.begin(), predecessors.end());
    }
    return false;
}

} // namespace pal4::mods::ordering
