#pragma once

#include "trial.h"
#include "battle_trial.h"
#include <cstdint>
#include <set>
#include <sstream>

namespace pal4::switch_game::bench {
// A survey is a table of immutable private save ranges, not an executable
// script. No paths, raw script text, extra CLI flags or player slot numbers.
struct SurveyEntry {
    std::string name, world, area, logical, mode, digest;
    std::uint64_t offset{}, size{};
    int seconds{};
    bool requestOriginalShadows{};
    bool Screening() const noexcept {
        return seconds==Trial::screenSeconds && (mode=="move" || mode=="story" || mode=="battle");
    }
    bool Walking() const noexcept {
        return mode=="walk" || mode=="walkprof" || mode=="walklow" || mode=="walkflat";
    }
    bool OriginalShadows() const noexcept { return Walking() || requestOriginalShadows; }

    static std::string Suite(std::string_view name) {
        const auto pos = name.find("--");
        if (!ValidName(name) || pos == name.npos || !ValidName(name.substr(0,pos)) ||
            !ValidName(name.substr(pos+2)) || name.find("--",pos+1) != name.npos)
            throw std::runtime_error("invalid survey name");
        return std::string(name.substr(0,pos));
    }
    static bool Id(std::string_view word) noexcept {
        return !word.empty() && word.size()<=16 &&
               word.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==word.npos;
    }
    static bool Matches(std::string_view expected,std::string_view value) noexcept {
        if (expected.size()!=value.size()) return false;
        for (std::size_t i=0;i<value.size();++i) {
            const char c=value[i];
            if (expected[i]!=(c>='a' && c<='z' ? c-'a'+'A' : c)) return false;
        }
        return true;
    }
    static SurveyEntry Read(std::istream& input,std::string_view target,std::uint64_t bytes) {
        const auto suite=Suite(target);
        std::set<std::string> names;
        SurveyEntry selected;
        if (!bytes || bytes>512u*1024u*1024u) throw std::runtime_error("invalid survey data size");
        for (std::string line; std::getline(input,line);) {
            SurveyEntry r;
            std::istringstream row(line);
            std::string preset,extra;
            if (line.size()>256 || !(row>>r.name>>r.world>>r.area>>r.logical>>r.mode>>r.seconds
                >>r.offset>>r.size>>r.digest) || ((row>>preset) && (preset!="original" || row>>extra)) ||
                Suite(r.name)!=suite ||
                !Id(r.world) || !Id(r.area) || !Id(r.logical) || !names.insert(r.name).second ||
                names.size()>512 || !r.size || r.size>8u*1024u*1024u ||
                r.offset>bytes || r.size>bytes-r.offset || r.digest.size()!=64 ||
                r.digest.find_first_not_of("0123456789abcdef")!=r.digest.npos ||
                (r.mode!="move" && r.mode!="still" && r.mode!="story" && r.mode!="battle" && r.mode!="gate" && !r.Walking()) ||
                (r.Walking() && (r.world!="Q02" || r.area!="Q02" || r.logical!="Q02")) ||
                (r.mode=="gate" && (r.world!="M19" || r.area!="1" || r.logical!="1" || r.seconds>60)) ||
                (r.mode=="battle")!=(r.world=="COMBATWORLD") ||
                (r.mode=="battle" && (CanonicalBattleArea(r.area)!=r.area || r.logical!=r.area)) ||
                (!r.Screening() && r.seconds<(r.mode=="move"?31:23)) || r.seconds>600)
                throw std::runtime_error("invalid survey table");
            r.requestOriginalShadows=preset=="original";
            if (r.name==target) selected=std::move(r);
        }
        if (!input.eof() || selected.name.empty()) throw std::runtime_error("missing survey row");
        return selected;
    }
    std::string Options() const {
        // Preserve the original matrix defaults. The shadow preset must not
        // change the motion script, force a detail level, or enable profiling.
        return Suite(name)+" 3 "+std::to_string(seconds)+(mode=="walkprof"?" 1":" 0")+
               (OriginalShadows()?" 1":" 0")+" 0 0 0 0 "+(mode=="move"?"1\n":"0\n");
    }
};

// The original M11 sandstorm locks input while moving the party. Its frames
// still count. It may not substitute for a controllable start, end or sweep.
class FieldControl {
    bool locked_{};
    std::uint64_t stormFrames_{};
public:
    void Observe(const SurveyEntry& entry,bool enabled,bool stormRunning) {
        if (!enabled && !(entry.mode=="move" && entry.world=="M11" &&
                          entry.area=="1" && entry.logical=="1" && stormRunning))
            throw std::runtime_error("survey field lost control");
        locked_=!enabled;
        if (locked_) ++stormFrames_;
    }
    // A valid sandstorm can straddle the requested end. Keep sampling every
    // submitted frame through release; a stuck script still fails below.
    bool AwaitRelease(std::uint64_t overrun,std::uint64_t hz) const noexcept {
        return locked_ && hz && overrun/hz<12;
    }
    std::uint64_t StormFrames() const {
        if (locked_) throw std::runtime_error("survey ended before sandstorm released control");
        return stormFrames_;
    }
};
} // namespace pal4::switch_game::bench
