#pragma once
#include "core/combat/bootstrap.h"
#include <memory>

namespace pal4::sdl_game {
class ChapterCombatApplication;
// Gives the shared bootstrap the live SDL application without a CEGUI lease.
class PortableCombatApplication final : public portable::IChapterCombatApplication {
public:
    explicit PortableCombatApplication(std::unique_ptr<ChapterCombatApplication>);
    ~PortableCombatApplication() override;
    ChapterCombatApplication& Application() noexcept;
    void SetElapsed(float) override;
    void PauseAudio(bool) noexcept override;
    void Close() override;
private:
    std::unique_ptr<ChapterCombatApplication> application_;
};
}
