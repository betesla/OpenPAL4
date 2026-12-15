#include "core/session/npc_gob_attachment.h"
#include "core/scene/game_scene_renderer.h"
#include "core/scene/scene_npcs.h"
#include "core/objects/base_object_lifecycle.h"
#include "core/scripting/script_npc_hand_effect.h"
#include "../scene/scene_gob_hand.h"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
struct ChapterNpcGobAttachment::Impl {
    struct Slot {
        BaseObjectState state;
        std::array<std::unique_ptr<ChapterSceneGobHand>,2> hands;
        std::array<EffectPlayback::Handle,2> effects{};
        std::array<bool,2> named_effect{};
        Slot(){state.Write(0x14u,1u);state.Write(0x520u,0xffffffffu);state.Write(0x528u,0xffffffffu);}
    };

    SceneNpcs& npcs;
    SceneObjects& objects;
    Renderer renderer;
    EffectPlayback& effects;
    std::vector<Slot> slots;

    Impl(SceneNpcs& npc_scene,SceneObjects& scene,Renderer graphics,EffectPlayback& playback)
        :npcs(npc_scene),objects(scene),renderer(std::move(graphics)),effects(playback),slots(npc_scene.States().size()){}
    ~Impl(){for(auto& slot:slots)for(std::size_t side=0;side<2;++side)ClearHand(slot,side);}

    void ClearEffect(Slot& slot,std::size_t side){
        if(auto& hand=slot.hands[side]){
            if(effects.Contains(hand->effect))effects.Stop(hand->effect);
            hand->effect={};
        }
        if(effects.Contains(slot.effects[side]))effects.Stop(slot.effects[side]);
        slot.effects[side]={};
        slot.named_effect[side]=false;
        const auto offset=side?0x528u:0x520u;
        slot.state.Write(offset,0xffffffffu);
        slot.state.Write(offset+4u,0u);
    }
    void ClearHand(Slot& slot,std::size_t side){
        ClearEffect(slot,side);
        slot.hands[side].reset();
    }
    ActorRenderer& Parent(std::size_t npc){
        const auto& state=npcs.States()[npc];
        return renderer().AttachmentGobRenderer(state.actor); // Same arena Actor storage as GOBs.
    }
    std::optional<Matrix> EffectHook(std::size_t npc,bool left){
        return Parent(npc).NamedHookWorldMatrix(left?"hook_ef_lhand":"hook_ef_rhand");
    }
    std::uint32_t SetupEffect(std::size_t npc,std::string_view name,bool left){
        auto& slot=slots.at(npc);
        const auto side=left?1u:0u;
        ClearEffect(slot,side);
        const auto hook=EffectHook(npc,left);
        if(!hook)return 0u;
        if(name.empty())return 1u;
        auto handle=effects.CreateUnpausedAt(name,{0.f,1.f,1.f},1,false);
        if(!effects.Contains(handle))return 1u;
        try{
            effects.Attach(handle,*hook);
            (void)effects.BeginWaiting(handle);
        }catch(...){effects.Stop(handle);throw;}
        slot.effects[side]=handle;
        slot.named_effect[side]=true;
        const auto offset=left?0x528u:0x520u;
        slot.state.Write(offset,handle.id);
        slot.state.Write(offset+4u,handle.system);
        return 1u;
    }
    std::uint32_t AttachUnit(std::size_t npc,std::string_view name,bool left){
        auto& slot=slots.at(npc);
        const auto side=left?1u:0u;
        ClearHand(slot,side);
        if(name.empty())return 1u;
        auto& parent=Parent(npc);
        const auto hook=parent.SceneHandHookMatrix(left);
        if(!hook)return 0u;
        auto handle=effects.CreateUnpausedAt(name,{(*hook)[12],(*hook)[13],(*hook)[14]},1,false);
        if(!effects.Contains(handle))return 0u;
        try{
            effects.SetPositionFollower(handle,[&parent,left]{
                const auto matrix=parent.SceneHandHookMatrix(left);
                if(!matrix)throw std::logic_error("live NPC hand hook disappeared");
                return Point3{(*matrix)[12],(*matrix)[13],(*matrix)[14]};
            });
            (void)effects.BeginWaiting(handle);
        }catch(...){effects.Stop(handle);throw;}
        slot.effects[side]=handle;
        const auto offset=left?0x528u:0x520u;
        slot.state.Write(offset,handle.id);
        slot.state.Write(offset+4u,handle.system);
        return 1u;
    }
    std::uint32_t AttachObject(std::size_t npc,std::uint32_t gob,std::string_view name,bool left){
        std::unique_ptr<ChapterSceneGobHand> hand;
        try{hand=std::make_unique<ChapterSceneGobHand>(objects,effects,gob);}
        catch(...){objects.ReleaseAttachmentGob(gob);throw;}
        auto& slot=slots.at(npc);
        const auto side=left?1u:0u;
        ClearHand(slot,side);
        if(!objects.AttachmentResource(gob))throw std::logic_error("NPC hand requires an animated GOB resource");
        const auto scale=objects.AttachmentScale(gob);
        hand->binding=Parent(npc).AttachSceneHand(renderer().AttachmentGobRenderer(hand->actor),
            slot.state,{scale,scale,scale},name,left,*hand);
        if(!hand->binding)throw std::logic_error("NPC GOB hand attachment unavailable");
        slot.hands[side]=std::move(hand);
        return 1u;
    }
    struct Script final:IScriptNpcHandEffectRuntime {
        static constexpr std::uint32_t gob_payload=16u,effect_payload=32u,npc_payload=48u;
        static constexpr std::uint32_t object=0x1000u,clump=0x2000u;
        Impl& owner;
        std::array<std::string_view,3> args;
        std::uint32_t gob{},npc{};
        bool left{};
        Script(Impl& runtime,std::array<std::string_view,3> arguments,bool left_hand)
            :owner(runtime),args(arguments),left(left_hand){}

        std::string_view Name(std::uint32_t token) const {return token?args.at(token-1u):std::string_view{};}
        std::uint32_t ReadWord(std::uint32_t address) override {
            for(std::uint32_t i=0;i<args.size();++i){
                const auto payload=16u*(i+1u);
                if(address==payload+4u)return args[i].empty()?0u:i+1u;
                if(address==payload+8u)return static_cast<std::uint32_t>(args[i].size());
            }
            if(address==object+0x14u)return clump;
            throw std::logic_error("unknown NPC hand script field");
        }
        std::uint32_t EmptyStringAddress() override {return 0u;}
        std::uint32_t NpcManager() override {return 1u;}
        std::uint32_t ObjectManager() override {return 2u;}
        std::uint32_t ArenaManager() override {return 3u;}
        std::uint32_t FindNpc(std::uint32_t,std::uint32_t name) override {
            const auto target=Name(name);
            const auto states=owner.npcs.States();
            const auto found=std::find_if(states.begin(),states.end(),[&](const auto& state){return state.name==target;});
            npc=found==states.end()?0u:static_cast<std::uint32_t>(found-states.begin())+1u;
            return npc;
        }
        std::uint32_t FindObject(std::uint32_t,std::uint32_t name) override {
            gob=owner.objects.FindAttachmentGob(Name(name));
            return gob?object:0u;
        }
        bool NameDiffersFromEmptyError(std::uint32_t,std::uint32_t length) override {return length!=0u;}
        void RemoveAnimatedObject(std::uint32_t,std::uint32_t) override {
            auto& slot=owner.slots.at(npc-1u);
            const auto side=left?1u:0u;
            if(slot.hands[side] && slot.hands[side]->gob==gob)owner.ClearHand(slot,side);
            owner.objects.RemoveAttachmentGob(gob);
        }
        std::uint32_t RenderUnit(std::uint32_t target,std::uint32_t,const std::array<float,3>&,std::uint32_t name,bool side) override {
            return owner.AttachUnit(target-1u,Name(name),side);
        }
        std::uint32_t RenderObject(std::uint32_t target,std::uint32_t,std::uint32_t,std::uint32_t name,bool side) override {
            return owner.AttachObject(target-1u,gob,Name(name),side);
        }
        std::uint32_t CleanupWeapons(std::uint32_t target) override {
            auto& slot=owner.slots.at(target-1u);
            for(std::size_t side=0;side<2;++side)owner.ClearHand(slot,side);
            return 1u;
        }
        std::uint32_t SetupLeftHandEffect(std::uint32_t target,std::uint32_t name) override {return owner.SetupEffect(target-1u,Name(name),true);}
        std::uint32_t SetupRightHandEffect(std::uint32_t target,std::uint32_t name) override {return owner.SetupEffect(target-1u,Name(name),false);}
        std::uint32_t UpdateWeaponEffects(std::uint32_t target) override {
            auto& slot=owner.slots.at(target-1u);
            for(std::size_t side=0;side<2;++side)owner.ClearEffect(slot,side);
            return 1u;
        }
    };
};

ChapterNpcGobAttachment::ChapterNpcGobAttachment(SceneNpcs& npcs,SceneObjects& objects,Renderer renderer,EffectPlayback& effects)
    :impl_(std::make_unique<Impl>(npcs,objects,std::move(renderer),effects)){}
ChapterNpcGobAttachment::~ChapterNpcGobAttachment()=default;
void ChapterNpcGobAttachment::Attach(std::string_view gob,std::string_view effect,std::string_view npc,bool left){
    Impl::Script script(*impl_,{gob,effect,npc},left);
    (void)ScriptNpcHandEffect::AttachGob(Impl::Script::gob_payload,Impl::Script::effect_payload,Impl::Script::npc_payload,left?1u:0u,script);
}
void ChapterNpcGobAttachment::Detach(std::string_view npc){
    Impl::Script script(*impl_,{std::string_view{},std::string_view{},npc},false);
    (void)ScriptNpcHandEffect::DetachGob(Impl::Script::npc_payload,script);
}
bool ChapterNpcGobAttachment::AttachEffect(std::string_view npc,std::string_view effect,bool left){
    Impl::Script script(*impl_,{npc,effect,{}},left);
    (void)ScriptNpcHandEffect::Attach(16u,32u,left?1u:0u,script);
    if(!script.npc)return false;
    const auto& slot=impl_->slots.at(script.npc-1u);
    const auto side=left?1u:0u;
    return slot.named_effect[side] && impl_->effects.Contains(slot.effects[side]);
}
void ChapterNpcGobAttachment::DetachEffects(std::string_view npc){
    Impl::Script script(*impl_,{npc,{},{}},false);
    (void)ScriptNpcHandEffect::Detach(16u,script);
}
void ChapterNpcGobAttachment::SynchronizeNpcCount(){impl_->slots.resize(impl_->npcs.States().size());}
void ChapterNpcGobAttachment::RetireNpc(std::size_t index){
    auto& p=*impl_;if(index>=p.slots.size())throw std::out_of_range("NPC attachment retirement index");
    for(std::size_t side=0;side<2;++side)p.ClearHand(p.slots[index],side);
}
void ChapterNpcGobAttachment::PrepareFrame(){
    for(std::size_t npc=0;npc<impl_->slots.size();++npc){
        auto& slot=impl_->slots[npc];
        for(std::size_t side=0;side<slot.hands.size();++side){
            if(auto& hand=slot.hands[side])hand->binding->Synchronize();
            if(!slot.named_effect[side] || !impl_->effects.Contains(slot.effects[side]))continue;
            const auto hook=impl_->EffectHook(npc,side!=0);
            if(!hook)throw std::logic_error("live NPC effect hook disappeared");
            impl_->effects.Attach(slot.effects[side],*hook);
        }
    }
}
void ChapterNpcGobAttachment::Draw(std::size_t npc){
    for(auto& hand:impl_->slots.at(npc).hands)if(hand)impl_->renderer().DrawAttachment(hand->actor);
}
bool ChapterNpcGobAttachment::Active() const noexcept {
    for(const auto& slot:impl_->slots){
        for(const auto& hand:slot.hands)if(hand)return true;
        for(const auto& effect:slot.effects)if(impl_->effects.Contains(effect))return true;
    }
    return false;
}
}
