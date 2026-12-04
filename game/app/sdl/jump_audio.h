#pragma once
#include "core/session/jump.h"
#include <cstdint>
#include <filesystem>
#include <memory>
namespace pal4::portable {enum class OpenAlDistanceModel;}
namespace pal4::sdl_game {
class ChapterCombatAudio;
// Borrows the existing audio owner; destroy this lease before that owner.
class ChapterJumpAudioBinding final {
public:
    ChapterJumpAudioBinding(portable::ChapterJumpAudio&,ChapterCombatAudio&);
    ~ChapterJumpAudioBinding();
    ChapterJumpAudioBinding(const ChapterJumpAudioBinding&)=delete;
    ChapterJumpAudioBinding& operator=(const ChapterJumpAudioBinding&)=delete;
    void Close() noexcept;
private:
    portable::ChapterJumpAudio* target_{};
};
// Exclusive SDL mixer postmix owner. Retire this before constructing Combat
// audio; recreate it only after the Combat owner has been destroyed.
class ChapterJumpAudioOwner final {
public:
    ChapterJumpAudioOwner(portable::ChapterJumpAudio&,const std::filesystem::path& game_data,std::uint64_t generation,portable::OpenAlDistanceModel);
    ~ChapterJumpAudioOwner();
    ChapterJumpAudioOwner(const ChapterJumpAudioOwner&)=delete;
    ChapterJumpAudioOwner& operator=(const ChapterJumpAudioOwner&)=delete;
    void Pump();void Pause(bool) noexcept;void Close() noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
