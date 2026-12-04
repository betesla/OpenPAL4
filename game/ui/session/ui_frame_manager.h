#pragma once
#include "core/scripting/global_key_down_handler.h"
#include "core/objects/object_memory.h"
#include "core/scripting/timed_callback_owner.h"
#include <cstdint>
#include <functional>
#include <memory>
class ChapterUiEventTree;

class ChapterUiInputServices : public pal4::IGlobalKeyDownSpecialRuntime {
public:
    virtual std::uint32_t CurrentModeObject() = 0;
    virtual std::uint32_t QueryMode(std::uint32_t) = 0;
    virtual std::uint32_t BinkPlayer() = 0;
    virtual bool BinkIsPlaying(std::uint32_t) = 0;
    virtual void CloseVideo(std::uint32_t) = 0;
};

// One owner for UIFrameManager's activity, timer and enabled flag. All
// callbacks and services are borrowed from the actual page/game owners.
class ChapterUiFrameManager final {
public:
    struct Handler {
        std::function<std::uint32_t()> on_push,on_resume,on_update;
        std::function<std::uint8_t(std::uint32_t)> key,contains_top,contains;
    };
    explicit ChapterUiFrameManager(ChapterUiInputServices&);
    ~ChapterUiFrameManager();
    ChapterUiFrameManager(const ChapterUiFrameManager&)=delete;
    ChapterUiFrameManager& operator=(const ChapterUiFrameManager&)=delete;
    pal4::portable::ObjectMemory& Memory() noexcept;
    pal4::portable::TimedCallbackOwner& Timer() noexcept;
    ChapterUiEventTree& Events() noexcept;
    std::uint32_t Address() const noexcept;
    void SetEnabled(bool);
    bool Enabled() const;
    std::uint32_t Register(Handler);
    std::uint32_t Push(std::uint32_t);
    std::uint32_t Remove(std::uint32_t);
    // Uses the original activity-array iteration and propagates callback errors.
    std::uint32_t NotifyActiveHandlers();
    void Unregister(std::uint32_t);
    std::uint32_t Active() const;
    bool DispatchKey(std::uint32_t originalKey);
    bool DispatchKeyUp(std::uint32_t originalKey);
    // Advances only +416; the application owns the remaining UI update order.
    void Advance(float elapsed);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
