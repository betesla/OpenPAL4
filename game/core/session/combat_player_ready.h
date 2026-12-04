#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {class ChapterCombatSystemOwner;class CombatStartOwner;class CombatSkillExecution;class CombatActorStartMotion;class CombatJointEventOwner;}

// Owns the Player extended ready callback. Dependencies must outlive it.
class ChapterCombatPlayerReady final {
public:
    using Decoder=std::function<std::uint32_t(std::uint32_t)>;
    using AutoAction=std::function<void(std::uint32_t)>;
    ChapterCombatPlayerReady(pal4::portable::CombatStartOwner&,
        pal4::portable::ChapterCombatSystemOwner&,pal4::portable::CombatSkillExecution&,
        pal4::portable::CombatActorStartMotion&,pal4::portable::CombatJointEventOwner&,
        pal4::NativeScriptEventRouter&,Decoder,AutoAction={});
    ~ChapterCombatPlayerReady();
    ChapterCombatPlayerReady(const ChapterCombatPlayerReady&)=delete;
    ChapterCombatPlayerReady& operator=(const ChapterCombatPlayerReady&)=delete;
    std::uint32_t ReadyActor() const noexcept;
    std::uint32_t ControlActor() const noexcept;
    bool ControlStarted() const noexcept;
    bool Uses(const pal4::portable::CombatStartOwner&,const pal4::portable::ChapterCombatSystemOwner&,
              const pal4::NativeScriptEventRouter&) const noexcept;
    // The repeat-action consumer clears all three extended-owner fields only
    // after its task and selection cleanup have completed.
    void ResetControl();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
