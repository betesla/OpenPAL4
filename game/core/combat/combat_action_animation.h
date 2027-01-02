#pragma once
#include <string_view>

namespace pal4::portable {
// ActorPlayback selects clips case-insensitively, but reports the spelling
// from the model. Keep the task's spelling while its clip is still playing;
// a genuinely different clip means the action was interrupted.
constexpr std::string_view CombatActionAnimationName(std::string_view playing,
                                                     std::string_view requested) noexcept {
    if(playing.size()!=requested.size())return playing;
    const auto fold=[](char c){return c>='A' && c<='Z'?static_cast<char>(c+'a'-'A'):c;};
    for(std::size_t i=0;i<playing.size();++i)
        if(fold(playing[i])!=fold(requested[i]))return playing;
    return requested;
}
} // namespace pal4::portable
