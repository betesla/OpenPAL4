#pragma once
#include <functional>
#include <memory>

namespace pal4::portable {
struct ChapterHost;
class IChapterCombatApplication {
public:
    virtual ~IChapterCombatApplication()=default;
    virtual void SetElapsed(float)=0;
    virtual void PauseAudio(bool) noexcept=0;
    virtual void Close()=0;
};
// Platform composition must supply a real application and retirement owner.
// No UI, renderer, input or audio implementation is invented by this class.
class ChapterCombatBootstrap final {
public:
    using Factory=std::function<std::unique_ptr<IChapterCombatApplication>()>;
    using Retire=std::function<void(IChapterCombatApplication&)>;
    ChapterCombatBootstrap(ChapterHost&,Factory,Retire);
    ~ChapterCombatBootstrap();
    ChapterCombatBootstrap(const ChapterCombatBootstrap&)=delete;
    ChapterCombatBootstrap& operator=(const ChapterCombatBootstrap&)=delete;
    IChapterCombatApplication* Current() const noexcept;
    void PauseAudio(bool) noexcept;
    void SetElapsed(float);
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
