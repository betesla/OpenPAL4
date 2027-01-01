#pragma once
#include <array>
#include <cstdint>
#include <functional>
namespace pal4::portable {
class IScriptServices;
using ScriptGlobals=std::array<std::int32_t,48>;
}
namespace pal4::story {
// BC_LINE has no serialized operand. Only a trusted cold module importer
// can attach a marker; the player never reads a PC or an address from a save.
struct Cue {
    using Local=std::function<std::int32_t(int)>;
    virtual ~Cue()=default;
    virtual bool wait(const void* execution,portable::IScriptServices&,const portable::ScriptGlobals&,
                      const Local&,std::uint64_t tag,std::size_t& resume)=0;
};
inline thread_local Cue* activeCue{};
inline thread_local bool storyHasFocus=true;
inline thread_local std::uint64_t cancelableStoryTicket{},cancelledStoryTicket{};
inline void StoryFocus(bool focused)noexcept{storyHasFocus=focused;}
inline bool CancelStoryWait()noexcept{
    if(!cancelableStoryTicket)return false;
    cancelledStoryTicket=cancelableStoryTicket;
    cancelableStoryTicket=0;
    return true;
}
}
