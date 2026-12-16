#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <stdexcept>
#include <vector>

namespace pal4::test {

// A target is the file label. elapsed is the *actual* original simulation
// time for that label. Zero target means advance without reading back.
struct EffectStep {
    std::uint32_t elapsed{}, clock{}, crt{}, range{}, target{};
    float delta{};
};

struct EffectSchedule {
    std::uint32_t epoch=1234, crt=1, range=1;
    std::array<float,3> target{};
    float offset_y=1;
    std::vector<EffectStep> steps;

    static EffectSchedule Fixed(std::span<const unsigned> targets) {
        EffectSchedule schedule;
        unsigned tick{};
        for (const auto target:targets) {
            while (tick*1000/60 < target) {
                const auto ms=++tick*1000/60;
                schedule.steps.push_back({ms,10000u+ms,0,0,0,1.f/60.f});
            }
            if (schedule.steps.empty() || schedule.steps.back().elapsed!=target ||
                schedule.steps.back().target)
                throw std::runtime_error("capture target is not a unique simulation tick");
            schedule.steps.back().target=target;
        }
        return schedule;
    }

    static EffectSchedule Read(const std::filesystem::path& path) {
        std::ifstream in(path);
        EffectSchedule schedule;
        if (!(in>>schedule.epoch>>schedule.crt>>schedule.range))
            throw std::runtime_error("missing original clock or seeds");
        // World placement affects floating-point precision and trail emission.
        std::ifstream placement(path.parent_path()/"origin.tsv");
        if (!(placement>>schedule.target[0]>>schedule.target[1]>>schedule.offset_y)
            || !std::isfinite(schedule.target[0]) || !std::isfinite(schedule.target[1])
            || !std::isfinite(schedule.offset_y))
            throw std::runtime_error("missing or invalid original fixture placement");
        std::uint32_t previous{}, last{};
        while ((in>>std::ws).peek()!=EOF) {
            EffectStep s;
            if (!(in>>s.elapsed>>s.clock>>s.crt>>s.range>>s.target)
                || s.elapsed<=previous || s.elapsed-previous>250
                || (s.target && (s.target<=last || s.target>s.elapsed || s.target<=previous)))
                throw std::runtime_error("invalid original frame trace");
            s.delta=float(s.elapsed-previous)*0.001f;
            previous=s.elapsed;
            if (s.target) last=s.target;
            schedule.steps.push_back(s);
        }
        if (!last || in.bad()) throw std::runtime_error("no original samples");
        return schedule;
    }
};
} // namespace pal4::test
