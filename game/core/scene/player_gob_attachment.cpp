#include "core/scene/player_gob_attachment.h"
#include "core/characters/player.h"
#include "core/scene/scene_objects.h"
#include "core/scene/game_scene_renderer.h"
#include "core/effects/effect_playback.h"
#include "scene_gob_hand.h"
#include <array>
#include <stdexcept>
namespace pal4::portable {
struct ChapterPlayerGobAttachment::Impl {
    using Hand=ChapterSceneGobHand;
    PlayerRoster& players;SceneObjects& objects;ChapterSceneRenderer& renderer;EffectPlayback& effects;
    std::array<std::array<std::unique_ptr<Hand>,2>,4> hands;
    std::array<std::array<EffectPlayback::Handle,2>,4> body_effects{};
    Impl(PlayerRoster& p,SceneObjects& o,ChapterSceneRenderer& r,EffectPlayback& e):players(p),objects(o),renderer(r),effects(e){}
};
ChapterPlayerGobAttachment::ChapterPlayerGobAttachment(PlayerRoster& p,SceneObjects& o,ChapterSceneRenderer& r,EffectPlayback& e):impl_(std::make_unique<Impl>(p,o,r,e)){}
ChapterPlayerGobAttachment::~ChapterPlayerGobAttachment(){
    for(auto& effects:impl_->body_effects)for(auto& effect:effects)if(impl_->effects.Contains(effect))impl_->effects.Stop(effect);
}
void ChapterPlayerGobAttachment::Attach(std::string_view gob,std::string_view effect,std::int32_t player,bool left){PlayerGobAttachment(*this).Attach(gob,effect,player,left);}
void ChapterPlayerGobAttachment::Detach(std::int32_t player){PlayerGobAttachment(*this).Detach(player);}
void ChapterPlayerGobAttachment::AttachPlayerEffect(std::int32_t player,std::string_view effect,bool left){PlayerGobAttachment(*this).AttachEffect(player,effect,left);}
void ChapterPlayerGobAttachment::DetachPlayerEffects(std::int32_t player){PlayerGobAttachment(*this).DetachEffects(player);}
bool ChapterPlayerGobAttachment::HasPlayer(std::int32_t player)const{return impl_->players.Prepared() && player>=0 && player<4;}
std::uint32_t ChapterPlayerGobAttachment::FindGob(std::string_view name)const{return impl_->objects.FindAttachmentGob(name);}
void ChapterPlayerGobAttachment::RemoveAnimatedGob(std::int32_t player,std::uint32_t gob,bool left){
    auto& s=*impl_;
    auto& hand=s.hands.at(static_cast<std::size_t>(player))[left?1:0];
    // SetupLeft/Right cleans its previous weapon before parenting the new
    // one. When it is the same clump, release this exact hand's lease first
    // so the arena's exclusive borrow invariant remains valid on reattach.
    if(hand && hand->gob==gob)hand.reset();
    s.objects.RemoveAttachmentGob(gob);
}
void ChapterPlayerGobAttachment::AttachGob(std::int32_t player,std::uint32_t gob,std::string_view effect,bool left){
    auto& s=*impl_;auto& hand=s.hands.at(static_cast<std::size_t>(player))[left?1:0];hand.reset();
    auto& body=s.body_effects.at(static_cast<std::size_t>(player))[left?1:0];if(s.effects.Contains(body))s.effects.Stop(body);
    auto& state=s.players.ScriptHandState(static_cast<std::uint32_t>(player));const auto offset=left?0x528u:0x520u;state.Write(offset,0xffffffffu);state.Write(offset+4,0);
    std::unique_ptr<Impl::Hand> next;
    try{next=std::make_unique<Impl::Hand>(s.objects,s.effects,gob);}
    catch(...){s.objects.ReleaseAttachmentGob(gob);throw;}
    if(!s.objects.AttachmentResource(gob))throw std::logic_error("GOB attachment requires its real scene resource");
    const auto scale=s.objects.AttachmentScale(gob);
    state.Write(0x14,1);
    next->binding=s.renderer.AttachmentPlayerRenderer(static_cast<std::size_t>(player)).AttachSceneHand(
        s.renderer.AttachmentGobRenderer(next->actor),state,{scale,scale,scale},effect,left,*next);
    if(!next->binding)throw std::logic_error("GOB hand attachment owner unavailable");
    hand=std::move(next);
}
void ChapterPlayerGobAttachment::AttachUnit(std::int32_t,std::string_view,bool){throw std::logic_error("unit hand effect requires the body-hook attachment owner");}
void ChapterPlayerGobAttachment::DetachGob(std::int32_t player){auto& hands=impl_->hands.at(static_cast<std::size_t>(player));for(auto& hand:hands)hand.reset();}
void ChapterPlayerGobAttachment::AttachEffect(std::int32_t player,std::string_view name,bool left){
    auto& s=*impl_;const auto index=static_cast<std::size_t>(player);const auto side=left?1u:0u;
    auto& existing=s.body_effects.at(index)[side];auto& state=s.players.ScriptHandState(static_cast<std::uint32_t>(player));
    // SetupRight/Left first cleans the weapon in that hand.
    s.hands.at(index)[side].reset();if(s.effects.Contains(existing))s.effects.Stop(existing);
    const auto offset=left?0x528u:0x520u;state.Write(offset,0xffffffffu);state.Write(offset+4,0);
    if(name.empty())return;
    auto& actor=s.renderer.AttachmentPlayerRenderer(index);const auto matrix=actor.SceneHandHookMatrix(left);
    if(!matrix)return; // Original Setup returns zero when this DFF has no selected hook.
    auto next=s.effects.CreateUnpausedAt(name,{(*matrix)[12],(*matrix)[13],(*matrix)[14]},1,false);
    if(!s.effects.Contains(next))return;
    try{
        s.effects.SetPositionFollower(next,[&actor,left]{const auto value=actor.SceneHandHookMatrix(left);if(!value)throw std::logic_error("live scene hand hook disappeared");return Point3{(*value)[12],(*value)[13],(*value)[14]};});
        (void)s.effects.BeginWaiting(next);
    }catch(...){s.effects.Stop(next);throw;}
    existing=next;state.Write(offset,next.id);state.Write(offset+4,next.system);
}
void ChapterPlayerGobAttachment::DetachEffects(std::int32_t player){
    auto& s=*impl_;auto& effects=s.body_effects.at(static_cast<std::size_t>(player));
    auto& state=s.players.ScriptHandState(static_cast<std::uint32_t>(player));
    for(unsigned side=0;side<2;++side){
        if(s.effects.Contains(effects[side]))s.effects.Stop(effects[side]);
        if(auto& hand=s.hands.at(static_cast<std::size_t>(player))[side];hand && s.effects.Contains(hand->effect))s.effects.Stop(hand->effect);
        const auto offset=side?0x528u:0x520u;state.Write(offset,0xffffffffu);state.Write(offset+4,0);
    }
}
void ChapterPlayerGobAttachment::PrepareFrame(){
    for(auto& hands:impl_->hands)for(auto& hand:hands)if(hand)hand->binding->Synchronize();
}
void ChapterPlayerGobAttachment::Draw(std::uint32_t player){
    for(auto& hand:impl_->hands.at(player))if(hand)impl_->renderer.DrawAttachment(hand->actor);
}
bool ChapterPlayerGobAttachment::Active()const noexcept{
    for(const auto& hands:impl_->hands)for(const auto& hand:hands)if(hand)return true;
    for(const auto& effects:impl_->body_effects)for(const auto& effect:effects)if(impl_->effects.Contains(effect))return true;
    return false;
}
}
