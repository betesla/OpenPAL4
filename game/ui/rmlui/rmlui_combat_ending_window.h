#pragma once

#include "../../app/combat/combat_ending_window_port.h"
#include "ui/game/dialog_assets.h"
#include <functional>

namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {class ControlPageView;class PlayerRoster;class SoundServices;}
namespace pal4::sdl_game {
class RmlCombatActivities;
class RmlCombatPages;

struct RmlCombatEndingWindowServices {
    std::function<void(std::uint32_t)> setResult,processPrize;
    std::function<std::uint32_t(unsigned,std::string_view)> acquireHint;
    std::function<void(std::uint32_t)> cleanupHint,releaseHint;
};

class RmlCombatEndingWindow final : public ICombatEndingWindowPort {
public:
    RmlCombatEndingWindow(RmlCombatPages&,std::shared_ptr<portable::ControlPageView>,
        portable::UiReader,portable::PlayerRoster&,ICombatSystemUiRuntime&,RmlCombatActivities&,
        portable::CombatTaskQueue&,portable::SoundServices&,NativeScriptEventRouter&,RmlCombatEndingWindowServices);
    ~RmlCombatEndingWindow() override;
    void SetVisible(bool);
    bool Visible() const noexcept;
    void Close();
    std::uint32_t Address() const noexcept override;
    std::uint32_t PresentationWord(std::uint32_t) const override;
    void WritePresentationWord(std::uint32_t,std::uint32_t) override;
    std::uint32_t ResolveIcon(std::uint32_t) override;
    portable::ChapterCombatReport& PresentationReport() override;
    bool UsesUi(const ICombatSystemUiRuntime&) const noexcept override;
    bool UsesQueue(const portable::CombatTaskQueue&) const noexcept override;
    void ValidateControl(std::uint32_t) override;
    void SetControlImage(std::uint32_t,std::uint32_t) override;
    bool SetActorCaption(std::uint32_t,std::string_view) override;
    bool SetScoreRank(std::uint32_t,std::uint32_t) override;
    void SetControlText(std::uint32_t,std::string_view) override;
    void SetControlVisible(std::uint32_t,bool) override;
    float ControlY(std::uint32_t) override;
    void SetControlY(std::uint32_t,float) override;
    float ControlHeight(std::uint32_t) override;
    float ControlHeight(std::uint32_t,std::uint32_t) override;
    void SetControlWidth(std::uint32_t,float) override;
    void SetControlHeight(std::uint32_t,std::uint32_t,float) override;
    void SetControlFormatting(std::uint32_t,std::uint32_t,std::uint32_t) override;
    float ControlTextHeight(std::uint32_t) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
