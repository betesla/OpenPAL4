#include "core/characters/monster_scene_interaction.h"
#include "core/characters/pal_actor_control.h"
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
[[noreturn]] void WrongOwner(){throw std::logic_error("monster interaction geometry belongs to MonsterInteraction");}
void Require(bool value){if(!value)throw std::logic_error("invalid monster chapter interaction state");}
}
MonsterChapterInteraction::MonsterChapterInteraction(MonsterChapterInteractionBindings b):bindings_(std::move(b)) {
    if(!bindings_.script_path || !bindings_.start_script || !bindings_.missing_script ||
       !bindings_.reactivate || !bindings_.unregister_movement)
        throw std::invalid_argument("monster chapter interaction requires live scene services");
}
bool MonsterChapterInteraction::PlayerControlBusy(){Require(bindings_.controller.Initialized());return bindings_.controller.OriginalState().words[0x2dc/4]!=0;}
float MonsterChapterInteraction::PlayerDistanceBase(){Require(bindings_.controller.Initialized());return bindings_.controller.State().collision_radius;}
void MonsterChapterInteraction::InitializeScripts(){Require(!initialized_);initialized_=true;}
std::string MonsterChapterInteraction::ArenaScriptPath(){Require(initialized_);path_=bindings_.script_path();Require(!path_.empty());return path_;}
bool MonsterChapterInteraction::ScriptCached(const std::string& full){Require(initialized_ && !path_.empty());return bindings_.scripts.HasActiveModule(full);}
std::uint32_t MonsterChapterInteraction::CreateInterpreter(const std::string& path,const std::string& full,const std::string& name){
    Require(initialized_ && !prepared_ && path==path_ && !name.empty() && full==path+"["+name+"]");
    function_=name;prepared_=true;return 1;
}
bool MonsterChapterInteraction::ExecuteInterpreter(std::uint32_t id){Require(prepared_ && id==1);queued_=bindings_.start_script(function_);return queued_;}
void MonsterChapterInteraction::HandleInterpreterError(std::uint32_t id){
    Require(prepared_ && queued_ && id==1);
}
void MonsterChapterInteraction::ReleaseInterpreter(std::uint32_t id){Require(prepared_ && id==1);prepared_=false;function_.clear();}
void MonsterChapterInteraction::ShowMissingScriptError(){Require(prepared_);bindings_.missing_script(function_);}
void MonsterChapterInteraction::CleanupScripts(){initialized_=false;prepared_=false;queued_=false;path_.clear();function_.clear();}
void MonsterChapterInteraction::ReactivateManager(std::uint32_t manager,std::uint32_t flag){bindings_.reactivate(manager,flag);}
void MonsterChapterInteraction::RestoreRenderCallback(std::uint32_t manager){bindings_.unregister_movement(manager);}
MonsterInteractionTarget MonsterChapterInteraction::Target(std::uint32_t){WrongOwner();}
double MonsterChapterInteraction::PlanarDistance(float,float){WrongOwner();}
std::array<float,3> MonsterChapterInteraction::TargetForward(std::uint32_t){WrongOwner();}
std::array<float,3> MonsterChapterInteraction::ManagerForward(std::uint32_t){WrongOwner();}
void MonsterChapterInteraction::NormalizeDirection(std::array<float,3>&){WrongOwner();}
double MonsterChapterInteraction::AngleForForwardDot(float){WrongOwner();}
std::string MonsterChapterInteraction::ReadScriptName(std::uint32_t,const std::array<std::uint32_t,4>&,const char*){WrongOwner();}
std::int32_t MonsterChapterInteraction::PendingStateCount(std::uint32_t){WrongOwner();}
}
