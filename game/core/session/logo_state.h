#pragma once

#include "core/session/logo_state_rules.h"
#include "core/session/state_registry.h"

namespace pal4::portable {
// The application runtime owns menu resources independently of a chapter.
// Entry can fail at a resource boundary before LogoState publishes its handle.
class IChapterLogoRuntime : public ILogoStateRuntime {
public:
    virtual void RollbackLogoEnter() noexcept = 0;
};

class ChapterLogoState final : public IChapterState {
public:
    explicit ChapterLogoState(std::shared_ptr<IChapterLogoRuntime>, std::uint32_t objectToken);
    ~ChapterLogoState() override;
    std::uint32_t Id() const noexcept override { return 0u; }
    bool Enter(std::uint32_t previous, std::uint32_t argument) override;
    void Leave(std::uint32_t next) override;
    std::uint32_t Update(float elapsed) override;
    void Render(std::uint32_t frame) override;
    bool NeedsLeave() const noexcept override { return active_; }
    bool CanRetire() const noexcept override { return !active_; }

private:
    std::shared_ptr<IChapterLogoRuntime> runtime_;
    std::uint32_t objectToken_;
    bool active_{};
};
}
