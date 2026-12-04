#pragma once
#include "core/effects/native_effect_sound.h"
#include <memory>
namespace pal4::portable {
class SoundServices;
class Sound3dServices;
// Reuses the platform-free PC effect-audio contract. The historical "Native"
// name does not imply a DLL dependency. Sample owners outlive detached effects.
class EffectAudio final:public pal4::INativeEffectSound {
public:
    explicit EffectAudio(SoundServices&,Sound3dServices* spatial=nullptr);
    ~EffectAudio()override;
    std::uint32_t Play(std::string_view,bool spatial,bool once,const std::array<float,3>&,float,float)override;
    bool Exists(std::uint32_t)override;
    bool Playing(std::uint32_t)override;
    bool Stop(std::uint32_t)override;
    bool SetPosition(std::uint32_t,const std::array<float,3>&)override;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
