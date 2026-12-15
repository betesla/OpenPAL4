#pragma once
#include "ui_frame_manager.h"

namespace pal4::portable { class ChapterApplicationStates; }
namespace pal4::sdl_game {
class Media;
// Borrows the application's active state registry and actual SDL media owner.
// Screenshot/timer shortcuts require the separately owned global-key services.
class ChapterSdlUiInputServices final : public ChapterUiInputServices {
public:
    ChapterSdlUiInputServices(portable::ChapterApplicationStates&,Media&,
                              IGlobalKeyDownSpecialRuntime* special=nullptr);
    std::uint32_t CurrentModeObject() override;
    std::uint32_t QueryMode(std::uint32_t) override;
    std::uint32_t BinkPlayer() override;
    bool BinkIsPlaying(std::uint32_t) override;
    void CloseVideo(std::uint32_t) override;
    void CaptureScreenshot() override;
    bool IsTimerFrameVisible(std::uint32_t) override;
    void DispatchTimerEvent(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t) override;
    std::uint32_t FindFrame(std::uint32_t,std::uint32_t) override;
    std::uint32_t CreateDocument() override;
    std::uint32_t FindAttribute(std::uint32_t,std::string_view) override;
    void SetAttributeInt(std::uint32_t,std::uint32_t) override;
    void AddAttributeInt(std::uint32_t,std::string_view,std::uint32_t) override;
    void ChangeGameState(std::uint32_t,std::uint32_t) override;
    void DestroyDocument(std::uint32_t) override;
private:
    IGlobalKeyDownSpecialRuntime& Special() const;
    portable::ChapterApplicationStates& states_;Media& media_;IGlobalKeyDownSpecialRuntime* special_;
};

class ChapterSdlUiFrameOwner final {
public:
    ChapterSdlUiFrameOwner(portable::ChapterApplicationStates& states,Media& media,
                           IGlobalKeyDownSpecialRuntime* special=nullptr)
        :services_(states,media,special),manager_(services_) {}
    ChapterUiFrameManager& Manager() noexcept{return manager_;}
private:
    ChapterSdlUiInputServices services_;ChapterUiFrameManager manager_;
};
}
