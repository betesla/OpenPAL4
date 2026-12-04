#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

namespace pal4::portable {
class ObjectMemory;

// Each owner publishes a separate collection through an ObjectMemory word.
// The memory and publication slot must outlive the queue.
class TimedCallbackOwner final {
public:
    using Callback = std::function<void()>;
    TimedCallbackOwner(ObjectMemory&, std::uint32_t publication_slot);
    ~TimedCallbackOwner();
    TimedCallbackOwner(const TimedCallbackOwner&) = delete;
    TimedCallbackOwner& operator=(const TimedCallbackOwner&) = delete;

    void Schedule(std::string_view, float, Callback);
    void Repeat(std::string_view, float, Callback);
    std::uint32_t CancelEvent(std::string_view);
    std::uint32_t CancelTimer(std::string_view);
    void Update(float);
    void ReleaseCallbacks();
    void Close();
    [[nodiscard]] std::uint32_t Address() const noexcept;
    [[nodiscard]] std::uint32_t EventCount() const noexcept;
    [[nodiscard]] std::uint32_t TimerCount() const noexcept;
    [[nodiscard]] std::size_t CallbackCount() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
