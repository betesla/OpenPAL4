#include "core/characters/controller_flash.h"
#include "core/characters/pal_actor_control_flash_effect.h"
#include <stdexcept>
namespace pal4::portable {
namespace {void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}}
struct ControllerFlash::Impl final:pal4::IActorControlFlashRuntime {
    EffectPlayback& playback;
    pal4::PalActorControlState state;
    std::uint32_t actor{};
    EffectMatrix parent=IdentityEffectMatrix();
    explicit Impl(EffectPlayback& owner):playback(owner){state.words[279]=0xffffffffu;}
    EffectPlayback::Handle Handle() const{return {state.words[279],state.words[280]};}
    void Store(EffectPlayback::Handle h){state.words[279]=h.id;state.words[280]=h.system;}
    void Check(const std::uint32_t* h) const{Require(h==state.words.data()+279,"foreign controller flash handle");}
    bool NeedsUpdate(std::uint32_t* h) override{Check(h);return playback.Contains(Handle());}
    void HandleEvent(std::uint32_t* h,std::uint32_t event) override{
        Check(h);Require(event==0,"invalid controller flash release mode");auto owned=Handle();playback.Release(owned,false);Store(owned);
    }
    pal4::ActorControlEffectHandle CreateEffect(std::string_view name,std::uint32_t parameter,std::uint32_t enabled,std::uint32_t extra) override{
        Require(name=="flash" && parameter==pal4::PalActorControlFlashEffect::kParameterAddress && enabled==1 && extra==0,"invalid controller flash creation");
        // IDA 84B1DC: (0,1,1). EffectPlayback's creation uses this same local origin.
        const auto h=playback.CreateWaiting(name,1,false);
        return {h.id,h.system};
    }
    std::uint32_t ReadEffectProperty(std::uint32_t token) override{Require(token==actor+1,"controller flash parent identity");return token;}
    void UpdateProperties(std::uint32_t* h,std::uint32_t token) override{Check(h);Require(token==actor+1,"controller flash parent identity");playback.Attach(Handle(),parent);}
};
ControllerFlash::ControllerFlash(EffectPlayback& owner):impl_(std::make_unique<Impl>(owner)){}
ControllerFlash::~ControllerFlash(){Clear();}
void ControllerFlash::Update(std::uint32_t actor,std::uint32_t mode,const EffectMatrix& parent){
    Require(actor<4,"invalid controller flash player");ValidateEffectMatrix(parent);
    auto& self=*impl_;self.actor=actor;self.parent=parent;self.state.words[33]=mode;
    (void)pal4::PalActorControlFlashEffect::Update(self.state,actor+1,self);
}
void ControllerFlash::RefreshParent(const std::function<EffectMatrix(std::uint32_t)>& get){
    if(!Active())return;
    auto& self=*impl_;self.parent=get(self.actor);self.playback.Attach(self.Handle(),self.parent);
}
bool ControllerFlash::Active() const{return impl_->playback.Contains(impl_->Handle());}
void ControllerFlash::Stop(){auto h=impl_->Handle();if(Active())impl_->playback.Stop(h);impl_->Store(h);}
void ControllerFlash::Clear(){auto h=impl_->Handle();if(Active())impl_->playback.Release(h,false);impl_->Store(h);}
EffectPlayback::Handle ControllerFlash::Handle() const{return impl_->Handle();}
}
