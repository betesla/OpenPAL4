#include "core/characters/player_scene_scripts.h"
#include "core/scene/arena.h"
#include "core/characters/player.h"
#include "core/characters/player_action.h"
#include "core/characters/player_walk.h"
#include "core/scene/scene_object_resource.h"
#include "core/scripting/script_player_actions.h"
#include "core/scripting/script_current_player_visibility.h"
#include "core/scene/game_arena_script_scene_callbacks.h"
#include <array>
#include <ostream>
#include <stdexcept>
#include <utility>
#include <exception>
namespace pal4::portable {
namespace {void Require(bool value,const char* text){if(!value)throw std::logic_error(text);}}
struct PlayerSceneScripts::Impl final:pal4::IScriptPlayerActionsRuntime,pal4::IScriptCurrentPlayerVisibilityRuntime,pal4::IGameArenaScriptSceneRuntime {
    // Same numeric identity domain as PlayerRoster::ActorIdentity.
    static constexpr std::uint32_t manager=0x10000,world=0x2000,camera=0x3000,tree=0x4000;
    PlayerRoster& players;PlayerActions& actions;PlayerWalks& walks;const ArenaResources& arena;
    PlayerSceneGeometry geometry;std::array<bool,4> touched{};
    std::uint32_t current{4};unsigned calls{};bool closed{},busy{};
    Impl(PlayerRoster& p,PlayerActions& a,PlayerWalks& w,const ArenaResources& scene,PlayerSceneGeometry g)
        :players(p),actions(a),walks(w),arena(scene),geometry(std::move(g)){
        Require(p.Prepared()&&!scene.description.world.empty()&&!scene.description.scene.empty()&&geometry.bind&&geometry.registered,
                "player scene scripts require real arena, roster and geometry owners");
        try{players.VisitActive([&](std::uint32_t index){Select(index);(void)Enter();});}
        catch(...){Close();throw;}
    }
    std::uint32_t Index(std::uint32_t identity)const{
        const auto i=players.FindActorIdentity(identity);Require(i.has_value(),"foreign player scene identity");return *i;
    }
    std::uint32_t Identity()const{Require(current<4,"player scene callback has no selected actor");return players.ActorIdentity(current);}
    std::shared_ptr<SceneObjectResource> Resource()const{
        auto resource=players.Resource(current);Require(resource&&!resource->GraphicsRetired(),"player scene requires its live graphics resource");return resource;
    }
    std::span<const std::uint32_t> Prefix()const{
        const auto words=players.ResourceWords(current);Require(words.size()>=92&&words[5],"player scene requires its actual resource prefix");return words;
    }
    void Select(std::uint32_t index){
        Require(!closed&&index<4,"invalid or retired player scene selection");players.RequireGraphicsRunning();
        actions.PrepareSceneResource(index);current=index;(void)Resource();
        // Existing canonical players use resource mode1 and the explicit
        // character pass. Mode0 needs its world-membership consumer first.
        Require(Prefix()[6]==1,"world-owned player script resources are not bound");touched[index]=true;
    }
    void Actor(std::uint32_t identity)const{Require(identity==Identity(),"player scene callback actor differs");}
    void Clump(std::uint32_t clump)const{Require(clump==Prefix()[5],"player scene callback clump differs");}
    std::uint32_t PlayerManager()override{return manager;}
    std::uint32_t PlayerByIndex(std::uint32_t owner,std::int32_t index)override{
        Require(owner==manager,"foreign player scene manager");return index>=0&&index<4?players.ActorIdentity(static_cast<std::uint32_t>(index)):0;
    }
    std::uint32_t UpdatePlayerStates(std::uint32_t,std::int32_t)override{throw std::logic_error("leader switching belongs to its actual owner");}
    std::uint32_t ArenaManager()override{Require(!closed,"retired player scene arena");return world;}
    void SetStateFlag(std::uint32_t identity,std::uint32_t flag)override{Actor(identity);Require(flag<=1,"invalid player activity flag");players.slots_[current].active=flag!=0;}
    std::uint32_t ScriptOnRemove(std::uint32_t owner,std::uint32_t identity)override{
        Require(owner==world,"foreign player removal arena");Select(Index(identity));
        const auto result=pal4::GameArenaScriptSceneCallbacks::RemoveObject(world,identity,*this);
        players.slots_[current].world.clear();players.slots_[current].scene.clear();return result;
    }
    std::uint32_t Enter(){
        auto& slot=players.slots_[current];slot.world=arena.description.world;slot.scene=arena.description.scene;
        return pal4::GameArenaScriptSceneCallbacks::AddObject(world,Identity(),*this);
    }
    std::uint32_t ScriptOnAdd(std::uint32_t owner,std::uint32_t identity)override{
        Require(owner==world,"foreign player entry arena");Select(Index(identity));return Enter();
    }
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==manager+0x2c50)return players.Leader();
        if(address==world+48)return 1; // This borrower is created only for the committed real arena.
        if(address==world+16)return camera;
        if(address==world+404)return walks.SceneFaceCount()?tree:0;
        const auto actor=Identity();
        if(address==actor+0x1f0)return players.Slots()[current].active;
        if(address==actor+0xb10)return players.Slots()[current].script_collision_attached;
        if(address==actor+20)return Prefix()[5];
        if(address==actor+24)return Prefix()[6];
        throw std::logic_error("player scene read outside its owned fields");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{
        Require(address==Identity()+0xb10&&value==0,"player scene write outside owned collision flag");
        players.slots_[current].script_collision_attached=false;
    }
    std::uint32_t MovementAdapter()override{throw std::logic_error("player collision attachment is not bound");}
    std::uint32_t SetClumpProperties(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{
        throw std::logic_error("player collision attachment is not bound");
    }
    std::uint32_t SetClumpRenderCallback(std::uint32_t,std::uint32_t)override{throw std::logic_error("attached player collision removal is not bound");}
    std::uint32_t Call(pal4::GameArenaScriptSceneCall op,std::uint32_t first,std::uint32_t second,std::uint32_t third)override{
        using Op=pal4::GameArenaScriptSceneCall;
        switch(op){
        case Op::SetAnimationFlag:Require(first==Identity()+0x170&&second==1,"invalid player restart callback");actions.SetTaskRestart(current,true);return 1;
        case Op::RenderCamera:Actor(first);Require(second==1&&third==camera,"invalid player scene camera");{
            const auto result=Resource()->SetShadowEnabled(true);players.resource_entered_[current]=true;return result;}
        case Op::CleanupCamera:Actor(first);{
            const auto result=Resource()->SetShadowEnabled(false);players.resource_entered_[current]=false;return result;}
        case Op::SetStateFlag:SetStateFlag(first,second);return second;
        case Op::CleanupObject:Actor(first);actions.CleanupTaskWeaponEffects(current);return first;
        case Op::GetObjectProperty:Actor(first);walks.ClearSceneProperties(current);return first;
        case Op::GetCharacterProperty:return static_cast<std::uint32_t>(walks.SceneFaceCount());
        case Op::InitializeProperties:Actor(first);Require(second==tree,"foreign player collision tree");walks.InitializeSceneProperties(current);return first;
        case Op::ProcessClumpAtomics:Clump(first);Require(second==world+300,"foreign player geometry queue");geometry.bind(current,true);return first;
        case Op::ProcessClumpAtomicsWrapper:Clump(first);geometry.bind(current,false);return first;
        // Mode0 and explicitly attached collisions have not been admitted.
        default:throw std::logic_error("player script scene operation requires its actual platform owner");
        }
    }
    void Close(){
        if(closed)return;
        Require(!busy,"cannot close dispatching player scene scripts");
        if(players.GraphicsSuspended()){
            // Complete graphics retirement already ran the real shadow camera
            // cleanup and released the old geometry queue. Do not call a dead
            // graphics resource or restart a frozen animation producer.
            // Validate every borrower before clearing any remaining CPU state.
            for(std::uint32_t i=0;i<4;++i)if(touched[i]){
                const auto resource=players.Resource(i);
                Require(resource&&resource->GraphicsRetired(),
                        "player scene shutdown requires completed graphics retirement");
                // A cancelled resume transaction restores the frozen canonical
                // image, including logical shadow-enable words. Physical GPU
                // lifetime is established by the actual resource owner above.
                Require(!players.Slots()[i].script_collision_attached,
                        "retired player collision attachment cleanup is not bound");
                for(const auto& effect:players.Slots()[i].named_weapon_effects)
                    Require(!effect,"retired player weapon cleanup is not bound");
            }
            for(std::uint32_t i=0;i<4;++i)if(touched[i]){
                walks.ClearSceneProperties(i);auto& slot=players.slots_[i];
                slot.active=false;slot.world.clear();slot.scene.clear();
                players.resource_entered_[i]=false;touched[i]=false;
            }
            closed=true;return;
        }
        for(std::uint32_t i=0;i<4;++i)if(touched[i]){(void)ScriptOnRemove(world,players.ActorIdentity(i));touched[i]=false;}
        closed=true;
    }
    ~Impl(){try{Close();}catch(...){std::terminate();}}
};
PlayerSceneScripts::PlayerSceneScripts(PlayerRoster& p,PlayerActions& a,PlayerWalks& w,const ArenaResources& arena,PlayerSceneGeometry g)
    :impl_(std::make_unique<Impl>(p,a,w,arena,std::move(g))){}
PlayerSceneScripts::~PlayerSceneScripts()=default;
bool PlayerSceneScripts::SetVisible(std::int32_t index,bool visible){
    auto& s=*impl_;Require(!s.closed&&!s.busy,"retired or dispatching player scene scripts");s.players.RequireGraphicsRunning();
    s.busy=true;struct Guard{bool& busy;~Guard(){busy=false;}} guard{s.busy};++s.calls;
    return pal4::ScriptPlayerActions::SetVisible(index,visible,s)!=0;
}
bool PlayerSceneScripts::SetCurrentVisible(bool visible){
    auto& s=*impl_;Require(!s.closed&&!s.busy,"player scene visibility owner is unavailable");s.players.RequireGraphicsRunning();
    s.busy=true;struct Guard{bool& busy;~Guard(){busy=false;}} guard{s.busy};++s.calls;
    return pal4::ScriptCurrentPlayerVisibility::Set(visible?1u:0u,s)!=0;
}
void PlayerSceneScripts::ValidateDraw(std::uint32_t player)const{
    const auto& s=*impl_;Require(!s.closed&&player<4&&s.players.Slots()[player].active,"invalid player scene render borrow");
    const auto& slot=s.players.Slots()[player];Require(slot.world==s.arena.description.world&&slot.scene==s.arena.description.scene&&s.geometry.registered(player),"player geometry queue is not registered in the active scene");
}
void PlayerSceneScripts::WriteReport(std::ostream& out)const{
    const auto& s=*impl_;out<<"{\"calls\":"<<s.calls<<",\"closed\":"<<(s.closed?"true":"false")<<",\"players\":[";
    for(std::uint32_t i=0;i<4;++i){if(i)out<<',';const auto& slot=s.players.Slots()[i];
        out<<"{\"index\":"<<i<<",\"active\":"<<(slot.active?"true":"false")<<",\"geometry\":"<<(!s.closed&&s.touched[i]&&s.geometry.registered(i)?"true":"false")
           <<",\"collision\":"<<(s.walks.ScenePropertiesBound(i)?"true":"false")<<'}';}
    out<<"]}";Require(bool(out),"cannot write player scene report");
}
void PlayerSceneScripts::Close(){impl_->Close();}
}
