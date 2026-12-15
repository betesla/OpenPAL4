#pragma once
#include "core/scripting/script_ui_countdown.h"
#include <functional>
#include <memory>

namespace pal4::portable {
// The portrait owns this timer separately from the game clock and combat timers.
class ChapterUiCountdown final : public IScriptUiCountdown {
public:
    using Expire=std::function<void(std::string_view)>;
    explicit ChapterUiCountdown(Expire);
    ~ChapterUiCountdown() override;
    void Start(std::uint32_t seconds,std::string_view callback) override;
    void Clear() override;
    std::uint32_t Pause() override;
    void Resume() override;
    void Advance(float elapsed);
    [[nodiscard]] std::uint32_t Remaining() const noexcept;
    [[nodiscard]] std::string_view Text() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
