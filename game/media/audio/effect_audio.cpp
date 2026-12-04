#include "media/audio/effect_audio.h"
#include "media/audio/sound.h"
#include "media/audio/sound_3d.h"
#include <map>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
struct EffectAudio::Impl {
    struct Voice {std::uint32_t handle;bool spatial;};
    SoundServices& samples;Sound3dServices* spatial;std::map<std::uint32_t,Voice> voices;std::uint32_t next=1;
    Impl(SoundServices& s,Sound3dServices* p):samples(s),spatial(p){}
};
EffectAudio::EffectAudio(SoundServices& s,Sound3dServices* p):impl_(std::make_unique<Impl>(s,p)){}
EffectAudio::~EffectAudio()=default;
std::uint32_t EffectAudio::Play(std::string_view p,bool spatial,bool once,const std::array<float,3>& position,float maximum,float minimum){
    auto& r=*impl_;if(spatial&&!r.spatial)throw std::logic_error("effect spatial audio consumer is not bound");
    if(r.next==std::numeric_limits<std::uint32_t>::max())throw std::overflow_error("effect audio handles exhausted");
    const auto voice=spatial?r.spatial->Play(p,position,once?1:0,maximum,minimum):r.samples.PlayEffectSample(p,once);
    if(!voice)return 0;
    try{r.voices.emplace(r.next,Impl::Voice{voice,spatial});}catch(...){if(spatial)(void)r.spatial->Stop(voice);else r.samples.StopSample(voice);throw;}
    return r.next++;
}
bool EffectAudio::Exists(std::uint32_t h){const auto it=impl_->voices.find(h);if(it==impl_->voices.end())return false;return it->second.spatial?impl_->spatial->Exists(it->second.handle):impl_->samples.SampleExists(it->second.handle);}
bool EffectAudio::Playing(std::uint32_t h){const auto it=impl_->voices.find(h);if(it==impl_->voices.end())return false;return it->second.spatial?impl_->spatial->IsPlaying(it->second.handle):impl_->samples.SamplePlaying(it->second.handle);}
bool EffectAudio::Stop(std::uint32_t h){auto& r=*impl_;const auto it=r.voices.find(h);if(it==r.voices.end())return false;const bool active=Exists(h);if(it->second.spatial)(void)r.spatial->Stop(it->second.handle);else r.samples.StopSample(it->second.handle);r.voices.erase(it);return active;}
bool EffectAudio::SetPosition(std::uint32_t h,const std::array<float,3>& p){const auto it=impl_->voices.find(h);if(it==impl_->voices.end()||!it->second.spatial)return false;return impl_->spatial->SetPosition(it->second.handle,p);}
}
