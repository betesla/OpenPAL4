#pragma once
#include <string>
#include <string_view>

namespace pal4::mods::focus {
// Only an active player's selected document owns a lease. SDL's application
// lifecycle is a separate, stronger signal than keyboard/window activation.
struct Window {
    bool focused{true},minimized{},suspended{},exclusive{};
};
struct Decision {
    bool story{},transport{},mute{},holdSimulation{},preventAutoMinimize{};
    bool operator==(const Decision&) const=default;
};
struct Policy {
    std::string owner,action;
    bool windowedOnly{},run{},keepAudio{},noMinimize{},muteOnBlur{};
    bool active() const noexcept {return !owner.empty() || muteOnBlur;}
    bool receipt(std::string_view source,std::string_view method,int flags) noexcept {
        if(action.empty() || owner!=source || action!=method || flags<0 || flags>7)return false;
        run=flags&1;keepAudio=flags&2;noMinimize=flags&4;
        return true;
    }
    Decision evaluate(Window w) const noexcept {
        const bool host=!owner.empty() && !(windowedOnly && w.exclusive);
        const bool absent=w.suspended || w.minimized;
        const bool available=!absent && w.focused;
        const bool background=host && !absent && !w.focused;
        // A manual minimize is never undone. System suspend never grants
        // background play. Explicit pauses are combined later by each owner.
        const bool play=available || (background && run);
        const bool audio=available || (background && keepAudio);
        // When simulation continues silently the cue's PCM clock must still run.
        return {play,audio || play,!audio && (muteOnBlur || host),!play && host,
                host && noMinimize};
    }
};
inline thread_local Policy current;
Policy Mounted();
} // namespace pal4::mods::focus
