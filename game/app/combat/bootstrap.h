#pragma once
#include <functional>
#include <memory>
union SDL_Event;
class ChapterUiSession;
namespace pal4::portable {struct ChapterHost;}
namespace pal4::sdl_game {
class ChapterCombatApplication;class Ui;
// Owns the SDL encounter application; all factory dependencies outlive it.
// Retire must complete actual Combat/Scene cleanup and shut down application
// states before the application and borrowed UI session can be released.
class ChapterCombatBootstrap final {
public:
    using Factory=std::function<std::unique_ptr<ChapterCombatApplication>(ChapterUiSession&)>;
    using Retire=std::function<void(ChapterCombatApplication&)>;
    using BorrowSession=std::function<ChapterUiSession&()>;
    using ReleaseSession=std::function<void(ChapterUiSession&)>;
    ChapterCombatBootstrap(portable::ChapterHost&,Ui&,Factory,Retire);
    ChapterCombatBootstrap(portable::ChapterHost&,BorrowSession,ReleaseSession,Factory,Retire);
    ~ChapterCombatBootstrap();
    ChapterCombatBootstrap(const ChapterCombatBootstrap&)=delete;
    ChapterCombatBootstrap& operator=(const ChapterCombatBootstrap&)=delete;
    void ObserveEvent(const SDL_Event&) noexcept;
    bool DispatchPointer();
    void PumpAudio();
    void PauseAudio(bool paused) noexcept;
    void SetElapsed(float);
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
