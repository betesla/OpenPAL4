#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <iosfwd>
#include <string_view>

namespace pal4::portable {struct ChapterHost;}

namespace pal4::switch_game::bench {
namespace story_detail {
struct Route {
    std::uint32_t id;
    std::string_view world,logical,file;
    std::array<std::string_view,4> takes;
};
// First four giCameraRunSingle calls after giCameraPrepare in each shipped
// script. These are ordered takes, not consecutive record indices. The first
// is generally a cut; repeating only that record would test a still frame.
inline constexpr std::array<Route,5> routes{{
    {44, "Q03","XN04Y","MC001",{"001","003","004","005"}}, // Q03 func2005
    {135,"Q06","Q06JH","MC001",{"001","002","004","005"}}, // Q06 func2029
    {146,"Q09","Q09Y", "MC002",{"003","004","006","005"}}, // Q09 func2005
    {190,"Q12","Q12",  "MC001",{"001","002","003","004"}}, // Q12 func2001
    {226,"M01","2",    "MC001",{"002","003","004","006"}}, // M01 func2005
}};

constexpr bool Matches(std::string_view input,std::string_view uppercase) noexcept {
    if(input.size()!=uppercase.size())return false;
    for(std::size_t i=0;i<input.size();++i){
        const char c=input[i];
        if((c>='a' && c<='z'?char(c-'a'+'A'):c)!=uppercase[i])return false;
    }
    return true;
}
constexpr const Route* Find(std::string_view world,std::string_view logical) noexcept {
    for(const auto& r:routes)if(Matches(world,r.world) && Matches(logical,r.logical))return &r;
    return nullptr;
}

// Q06_Q06JH_init calls func2029 (including giArenaReady) only at 141800.
// An unrelated donor can finish the empty init with the field still closed.
// Never enter the field for a live, nested or genuine story invocation.
constexpr bool NeedsCameraEntry(const Route& r,int progress,bool finished,std::size_t depth) noexcept {
    return r.id==135 && r.world=="Q06" && r.logical=="Q06JH" &&
           progress!=141800 && finished && depth==1;
}

struct Playback {
    std::uint32_t issued{},completed{};
    // Advance only after both the task and its listener wait were retired
    // by the normal session update. Do not advance the game clock here.
    template<class Start>
    bool Pump(const Route& route,bool playing,bool waiting,Start start){
        if(playing || waiting)return true;
        completed=issued;
        if(!start(route.takes[completed%route.takes.size()]))return false;
        ++issued;
        return true;
    }
};
}

constexpr bool IsStoryTrial(std::string_view world,std::string_view logical) noexcept {
    return story_detail::Find(world,logical)!=nullptr;
}

// Disposable QA fixture only. No script entry points, control handoff, or
// encounter actors are injected; do not label this as a story playthrough.
class StoryTrial final {
public:
    // Call before every session update, including after Ready().
    void Step(portable::ChapterHost&,std::string_view world,std::string_view logical);
    bool Ready() const noexcept {return poseChanges_!=0;}
    void Report(std::ostream&) const;
private:
    const story_detail::Route* route_{};
    story_detail::Playback playback_;
    std::array<float,6> lastPose_{};
    std::uint32_t poseChanges_{};
    bool enteredForCamera_{};
    std::chrono::steady_clock::time_point deadline_{};
};
}
