#include "core/characters/monster_script_visibility.h"
#include "core/characters/monster_scene_runtime.h"
#include "core/characters/monster_scene_lifecycle.h"
#include "core/scripting/script_monster_visibility.h"
#include <algorithm>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {
namespace {
constexpr std::uint32_t kPayload=0x1000u;
constexpr std::uint32_t kNameToken=0x1004u;
constexpr std::uint32_t kManagerToken=0x1008u;
constexpr std::uint32_t kArenaToken=0x2000u;

std::int32_t CompareAsciiIgnoreCase(std::string_view lhs,std::string_view rhs){
    const auto fold=[](unsigned char value){return value>='A'&&value<='Z'?value+('a'-'A'):value;};
    const auto count=std::min(lhs.size(),rhs.size());
    for(std::size_t i=0;i<count;++i){
        const auto a=fold(static_cast<unsigned char>(lhs[i]));
        const auto b=fold(static_cast<unsigned char>(rhs[i]));
        if(a!=b)return a<b?-1:1;
    }
    return lhs.size()==rhs.size()?0:(lhs.size()<rhs.size()?-1:1);
}

struct Runtime final:IScriptMonsterVisibilityRuntime {
    MonsterSceneRuntime& scene;MonsterSceneLifecycle& lifecycle;std::string_view query;
    Runtime(MonsterSceneRuntime& s,MonsterSceneLifecycle& l,std::string_view n):scene(s),lifecycle(l),query(n){}
    MonsterSceneActor& Actor(std::uint32_t token){
        for(std::size_t i=0;i<scene.ActorCount();++i)if(scene.Actor(i).ManagerToken()==token)return scene.Actor(i);
        throw std::logic_error("foreign script monster identity");
    }
    MonsterSceneActor& Animation(std::uint32_t address){
        if(address<0x170u)throw std::logic_error("foreign script monster animation");
        return Actor(address-0x170u);
    }
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==kPayload+4u)return kNameToken;
        if(address>=0x654u){
            auto& actor=Actor(address-0x654u);
            return actor.State().words[0x654/4];
        }
        throw std::logic_error("monster visibility read requires its bound resource owner");
    }
    std::uint32_t EmptyStringAddress()override{return kNameToken;}
    std::uint32_t MonsterManager()override{return kManagerToken;}
    std::uint32_t FindMonster(std::uint32_t owner,std::uint32_t name)override{
        if(owner!=kManagerToken||name!=kNameToken)throw std::logic_error("foreign script monster lookup");
        const auto* actor=scene.FindActor(query);
        return actor?actor->ManagerToken():0;
    }
    std::uint32_t FindMonsterInfo(std::uint32_t owner,std::uint32_t name)override{
        if(owner!=kManagerToken || name!=kNameToken)throw std::logic_error("foreign script monster info lookup");
        auto* actor=scene.FindActor(query);
        return actor?actor->Behavior().SourceToken():0u;
    }
    std::string_view AnimationName(std::uint32_t animation)override{return Animation(animation).AnimationName();}
    std::int32_t CompareIgnoreCase(std::string_view lhs,std::string_view rhs)override{return CompareAsciiIgnoreCase(lhs,rhs);}
    std::uint32_t PlayAnimation(std::uint32_t animation,std::string_view name)override{return Animation(animation).SelectAnimation(name)?1u:0u;}
    void SetStateFlag(std::uint32_t actor,std::uint32_t value)override{
        if(value>1)throw std::logic_error("invalid monster activity");
        Actor(actor).State().words[0x1f0/4]=value;
    }
    void ReplaceComponent(std::uint32_t monster,std::uint32_t component,std::uint32_t enabled)override{
        if(enabled!=1u||component==0u)throw std::logic_error("invalid monster script component replacement");
        auto& actor=Actor(monster);
        if(actor.Behavior().SourceToken()!=component)throw std::logic_error("monster script component identity changed");
        (void)actor.ReplaceBehaviorComponent(component,true);
    }
    void CleanupBuffers(std::uint32_t actor,std::uint32_t mode)override{
        if(mode!=1)throw std::logic_error("invalid monster cleanup mode");
        (void)Actor(actor).CleanupSceneBehavior();
    }
    std::uint32_t ArenaManager()override{return kArenaToken;}
    std::uint32_t EnterCharacter(std::uint32_t owner,std::uint32_t token)override{
        if(owner!=kArenaToken)throw std::logic_error("foreign monster script arena");
        return lifecycle.EnterScript(Actor(token).Handle());
    }
    std::uint32_t LeaveCharacter(std::uint32_t owner,std::uint32_t token)override{
        if(owner!=kArenaToken)throw std::logic_error("foreign monster script arena");
        return lifecycle.LeaveScript(Actor(token).Handle());
    }
};
}
bool SetMonsterScriptHide(MonsterSceneRuntime& scene,MonsterSceneLifecycle& lifecycle,std::string_view name,bool enabled){
    if(!scene.ActorsBound()||scene.Failed()||name.find('\0')!=std::string_view::npos)throw std::logic_error("monster visibility requires its live scene");
    Runtime runtime(scene,lifecycle,name);
    return ScriptMonsterVisibility::SetHide(kPayload,enabled?1:0,runtime)!=0;
}
bool SetMonsterScriptVisible(MonsterSceneRuntime& scene,MonsterSceneLifecycle& lifecycle,std::string_view name,bool visible){
    if(!scene.ActorsBound()||scene.Failed()||name.find('\0')!=std::string_view::npos)throw std::logic_error("monster visibility requires its live scene");
    Runtime runtime(scene,lifecycle,name);
    return ScriptMonsterVisibility::SetVisible(kPayload,visible?1:0,runtime)!=0;
}
bool GetMonsterScriptVisible(MonsterSceneRuntime& scene,std::string_view name){
    if(!scene.ActorsBound()||scene.Failed()||name.find('\0')!=std::string_view::npos)throw std::logic_error("monster visibility requires its live scene");
    auto* actor=scene.FindActor(name);
    return actor && actor->State().words[0x1f0/4]!=0u;
}
void WriteMonsterSceneState(MonsterSceneRuntime& scene,MonsterSceneLifecycle& lifecycle,std::ostream& output){
    output<<"{\"actors\":[";
    for(std::size_t i=0;i<scene.ActorCount();++i){if(i)output<<',';auto& actor=scene.Actor(i);const auto& s=actor.State();
        output<<"{\"index\":"<<actor.Handle().index<<",\"active\":"<<(s.words[0x1f0/4]?"true":"false")
              <<",\"registered\":"<<(lifecycle.Registered(actor.Handle())?"true":"false")
              <<",\"behavior_child\":"<<s.words[0x6d0/4]<<",\"tasks\":"<<actor.Behavior().TaskCount()
              <<",\"scheduler\":"<<(actor.Behavior().SchedulingEnabled()?"true":"false")<<'}';
    }
    output<<"]}";if(!output)throw std::runtime_error("cannot write monster scene state");
}
}
