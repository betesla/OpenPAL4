#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

namespace pal4::portable {
struct ChapterHost;
// Optional render-thread policy. Never changes scene activation, placement,
// interaction eligibility or animation clocks. An inset is consumed once.
struct ActorPresentation {
    const ChapterHost* owner{};
    std::uint64_t context{};
    std::function<bool(bool,std::size_t)> hidden;
    std::function<void(ChapterHost&)> inset;
};
inline thread_local ActorPresentation actorPresentation;
inline bool HiddenForView(const ChapterHost& host,std::uint64_t context,bool npc,std::size_t slot){
    const auto& p=actorPresentation;
    return p.owner==&host && p.context==context && p.hidden && p.hidden(npc,slot);
}
}
