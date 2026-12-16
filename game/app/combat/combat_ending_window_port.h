#pragma once

#include <cstdint>
#include <string_view>

namespace pal4 {class ICombatSystemUiRuntime;}
namespace pal4::portable {class CombatTaskQueue;struct ChapterCombatReport;}

class ICombatEndingWindowPort {
public:
    virtual ~ICombatEndingWindowPort()=default;
    virtual std::uint32_t Address() const noexcept=0;
    virtual std::uint32_t PresentationWord(std::uint32_t) const=0;
    virtual void WritePresentationWord(std::uint32_t,std::uint32_t)=0;
    virtual std::uint32_t ResolveIcon(std::uint32_t)=0;
    virtual pal4::portable::ChapterCombatReport& PresentationReport()=0;
    virtual bool UsesUi(const pal4::ICombatSystemUiRuntime&) const noexcept=0;
    virtual bool UsesQueue(const pal4::portable::CombatTaskQueue&) const noexcept=0;
    virtual void ValidateControl(std::uint32_t)=0;
    virtual void SetControlImage(std::uint32_t,std::uint32_t)=0;
    // Authored layouts own the name text. Legacy windows use the name sprite.
    virtual bool SetActorCaption(std::uint32_t,std::string_view){return false;}
    // Modern text-based score glyph; false retains the original image path.
    virtual bool SetScoreRank(std::uint32_t,std::uint32_t){return false;}
    virtual void SetControlText(std::uint32_t,std::string_view)=0;
    virtual void SetControlVisible(std::uint32_t,bool)=0;
    virtual float ControlY(std::uint32_t)=0;
    virtual void SetControlY(std::uint32_t,float)=0;
    virtual float ControlHeight(std::uint32_t)=0;
    virtual float ControlHeight(std::uint32_t,std::uint32_t metric)=0;
    virtual void SetControlWidth(std::uint32_t,float)=0;
    virtual void SetControlHeight(std::uint32_t,std::uint32_t metric,float)=0;
    virtual void SetControlFormatting(std::uint32_t,std::uint32_t,std::uint32_t)=0;
    virtual float ControlTextHeight(std::uint32_t)=0;
};
