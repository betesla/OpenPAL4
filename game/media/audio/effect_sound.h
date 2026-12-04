#pragma once
#include "core/effects/effect_tasks.h"
#include "core/effects/native_effect_sound.h"
namespace pal4::portable {
class EffectSound final:public EffectSoundTarget {
public:
    EffectSound(const BinaryXmlNode&,std::uint32_t& shared_instances,pal4::INativeEffectSound*);
    ~EffectSound()override;
    EffectSound(const EffectSound&)=delete;
    EffectSound& operator=(const EffectSound&)=delete;
    void PlaySound(bool once)override;
    void StopSound()override;
    void Reset();
    void SetTimedMode(bool);
    void Advance(double);
    void SetParentTransform(const std::array<float,16>&);
    const std::array<float,16>& Transform()const;
    double Duration()const;
    void WriteReport(std::ostream&)const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
