#pragma once
#include "paths.h"
#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>
#include <string>

namespace pal4::switch_game::bench {
// Reports are checkpoints, not just progress text. Never advance from an
// incomplete handoff, or reimport over an interrupted case on restart.
inline bool NextCase(const std::filesystem::path &base, std::string &op, std::string &name,
                     std::ostream &out) {
    std::ifstream plan(base / "plan.txt");
    if (!plan) return false;
    while (plan >> op) {
        if (!(plan >> name) || !ValidName(name) ||
            (op != "run" && op != "base" && op != "import"))
            throw std::runtime_error("bad QA plan");
        const auto path = base / (name + ".txt");
        if (!std::filesystem::exists(path)) return true;
        std::ifstream report(path);
        std::string line, last;
        while (std::getline(report, line))
            if (!line.empty()) last = line;
        out << name << ": " << last << '\n';
        const bool timedSample = op != "import" && last.starts_with("SAMPLED partial_route code=5 ");
        if (!timedSample && last != "OK" && !last.starts_with("OK ")) {
            out << "Stopped: incomplete or failed case. Check report.\n";
            return false;
        }
    }
    out << "QA plan complete. Press + to exit.\n";
    return false;
}
} // namespace pal4::switch_game::bench
