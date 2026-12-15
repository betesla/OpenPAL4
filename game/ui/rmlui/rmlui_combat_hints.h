#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
namespace pal4::portable {class ControlPageView;}
class ChapterUiFrameManager;
namespace pal4::sdl_game {
// Six independent original-layout hints share the real Combat UI timer.
// Frame manager and factory outlive this owner; Close before retiring either.
class RmlCombatHints final {
public:
    using ViewFactory=std::function<std::shared_ptr<portable::ControlPageView>(unsigned)>;
    RmlCombatHints(ChapterUiFrameManager&,ViewFactory);
    ~RmlCombatHints();
    RmlCombatHints(const RmlCombatHints&)=delete;
    RmlCombatHints& operator=(const RmlCombatHints&)=delete;
    std::uint32_t Ensure(std::uint32_t variant);
    std::uint32_t AcquireLevelUp(unsigned slot,std::string_view prefix);
    void SetFlag(std::uint32_t,std::uint8_t);
    void Show(std::uint32_t,std::u32string_view,float x,float y,float seconds,std::uint8_t flag);
    void ShowLevelUp(std::uint32_t,std::string_view utf8,float x,float y,float seconds);
    void Cleanup(std::uint32_t);
    void ReleaseLevelUp(std::uint32_t);
    std::shared_ptr<portable::ControlPageView> View(unsigned)const;
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
