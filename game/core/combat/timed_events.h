#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace pal4::portable {
class ChapterCombatSystemOwner;
class TimedCallbackOwner;

// Owns and publishes the System+412 event/timer collection. Callback objects
// are owned by the queue and may cancel/schedule callbacks during dispatch.
class ChapterCombatTimedEvents final {
public:
    using Callback = std::function<void()>;
    explicit ChapterCombatTimedEvents(ChapterCombatSystemOwner&);
    ~ChapterCombatTimedEvents();
    ChapterCombatTimedEvents(const ChapterCombatTimedEvents&) = delete;
    ChapterCombatTimedEvents& operator=(const ChapterCombatTimedEvents&) = delete;

    void Schedule(std::string_view name, float delay, Callback);
    void Repeat(std::string_view name, float period, Callback);
    std::uint32_t CancelEvent(std::string_view name);
    std::uint32_t CancelTimer(std::string_view name);
    void Update(float elapsed);
    void ReleaseCallbacks();
    void Close();
    [[nodiscard]] std::uint32_t Address() const noexcept;
    [[nodiscard]] std::uint32_t EventCount() const noexcept;
    [[nodiscard]] std::uint32_t TimerCount() const noexcept;
    [[nodiscard]] std::size_t CallbackCount() const noexcept;
private:
    std::unique_ptr<TimedCallbackOwner> impl_;
};
}
