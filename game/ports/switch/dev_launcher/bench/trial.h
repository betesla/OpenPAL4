#pragma once
#include "paths.h"
#include <filesystem>
#include <istream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::switch_game::bench {
struct Trial {
    static constexpr int screenSeconds=9;
    std::string fixture;
    int slot{}, seconds{};
    bool profile{}, shadows{};
    int route{}; // 0 stationary, 1 M01/1 11100, 2 Q01/N02 11500
    int culling{}; // 0 player default, 1 worker, 2 worker + serial verification, 3 serial
    int detail{}; // 0 platform default, 1 smooth, 2 full
    bool sweep{}; // fixed right stick script, independent of departure navigation
    int arrivalDwell{}; // optional functional check, never a survey

    static Trial Read(std::istream &in) {
        Trial t;
        if (!(in >> t.fixture >> t.slot >> t.seconds >> t.profile >> t.shadows >> t.route) ||
            !ValidName(t.fixture) || t.slot < 3 || t.slot > 99 || t.seconds < 7 || t.seconds > 600 ||
            t.route < 0 || t.route > 2)
            throw std::runtime_error("invalid trial");
        in >> std::ws;
        if (!in.eof()) {
            if (!(in >> t.culling) || t.culling < 0 || t.culling > 3 || (t.culling == 2 && !t.profile))
                throw std::runtime_error("invalid cull mode");
            in >> std::ws;
        }
        if (!in.eof()) {
            if (!(in >> t.detail) || t.detail < 0 || t.detail > 2)
                throw std::runtime_error("invalid detail mode");
            in >> std::ws;
        }
        if (!in.eof()) {
            // Keep the old slot in saved camera plans, but never allow a
            // fill-rate probe to run as a native resolution measurement.
            int reserved{};
            if (!(in >> reserved) || reserved != 0)
                throw std::runtime_error("trial requires native resolution");
            in >> std::ws;
        }
        if (!in.eof()) {
            if (!(in >> t.sweep) || (t.sweep && (t.route || (t.seconds < 25 && t.seconds != screenSeconds))))
                throw std::runtime_error("invalid camera sweep");
            in >> std::ws;
        }
        if (!in.eof()) {
            if (!t.route || !(in >> t.arrivalDwell) || t.arrivalDwell < 1 ||
                t.arrivalDwell > 300 || t.arrivalDwell >= t.seconds)
                throw std::runtime_error("invalid departure dwell");
            in >> std::ws;
            if (!in.eof()) throw std::runtime_error("extra trial arguments");
        }
        return t;
    }
    std::vector<std::string> Arguments(const char *path, const std::filesystem::path &base) const {
        std::vector<std::string> args{path, "--load-slot", std::to_string(slot),
                                      shadows ? "--original-shadows" : "--no-shadows"};
        if (profile) args.emplace_back("--profile-frames");
        if (route) args.insert(args.end(), {"--test-departure-from-save", "--test-realtime-departure",
                                             "--test-departure-waypoints", (base / "waypoints").string()});
        if (route == 2) args.emplace_back("--test-departure-tail");
        if (arrivalDwell)
            args.insert(args.end(), {"--hidden", "--test-departure-dwell", std::to_string(arrivalDwell)});
        return args;
    }
    bool StartAt(std::string_view world, std::string_view area, int story, bool enabled) const noexcept {
        if (route == 1) return world == "M01" && area == "1" && story == 11100 && enabled;
        if (route == 2) return world == "Q01" && area == "Q01" && story == 11500 && enabled;
        return true;
    }
    // The full-story test returns 5 if it was interrupted before reaching
    // M02/1. Only the host's own stopwatch can end an intentional sample.
    // An early navigation, runtime or movie failure must stop the QA plan.
    bool PartialRoute(int code, bool expired) const noexcept {
        return route != 0 && !arrivalDwell && expired && code == 5;
    }
    // The departure driver returns 5 if it never reaches its successful
    // boundary. Also require that the destination was actually presented.
    bool CompletedRoute(int code, std::string_view scene, int story) const noexcept {
        return route != 0 && code == 0 && scene == "M02/1" && story == 20200;
    }
};
} // namespace pal4::switch_game::bench
