#include "debug_report.h"
#include "factory.h"
#include "core/characters/actor_renderer.h"
#include "core/combat/combat_roster.h"
#include "core/combat/combat_world_scene.h"
#include <iomanip>
#include <ostream>

namespace pal4::sdl_game {
namespace {
template<class T> void Array(std::ostream& out,const T& values){
    out<<'[';bool first=true;for(const auto& value:values){if(!first)out<<',';first=false;out<<value;}out<<']';
}
void MatrixState(std::ostream& out,const portable::ActorMatrixState& value){
    out<<"{\"components_bits\":";Array(out,value.components);out<<",\"flags\":"<<value.flags<<'}';
}
void Frame(std::ostream& out,const portable::ActorFrameState& frame){
    out<<"{\"modelling\":";MatrixState(out,frame.modelling);out<<",\"cached_ltm\":";MatrixState(out,frame.ltm);
    out<<",\"flags\":"<<unsigned(frame.flags)<<",\"private_flags\":"<<unsigned(frame.private_flags)<<'}';
}
}
void WriteCombatDebugReport(std::ostream& out,const CombatInputObservation& input,portable::CombatWorldScene* world,
                            const portable::CombatRoster* roster){
    out<<std::setprecision(9)<<"{\"schema\":1,\"available\":"<<(input.available?"true":"false")
       <<",\"world_available\":"<<(world?"true":"false")<<",\"system_phase\":"<<input.system_phase
       <<",\"system_result\":"<<input.system_result<<",\"control_started\":"<<(input.control_started?"true":"false")
       <<",\"control_actor\":"<<input.control_actor<<",\"target_active\":"<<(input.target_active?"true":"false")
       <<",\"target_valid\":"<<(input.target_valid?"true":"false")<<",\"target\":"<<input.target<<",\"actors\":[";
    bool first=true;
    for(const auto& a:input.actors){if(!first)out<<',';first=false;
        out<<"{\"actor\":"<<a.actor<<",\"id\":"<<a.record_id<<",\"player\":"<<(a.player?"true":"false")
           <<",\"facet_state\":"<<a.facet_state<<",\"turn_count\":"<<a.turn_count<<",\"hp\":"<<a.hp
           <<",\"mp\":"<<a.mp<<",\"rage\":"<<a.rage<<",\"health_state\":"<<a.health_state<<",\"action_progress\":";
        if(a.action_progress)out<<*a.action_progress;else out<<"null";
        out<<",\"stats\":";Array(out,a.stats);out<<",\"equipment\":";Array(out,a.equipment);
        out<<",\"equipment_definitions\":";Array(out,a.equipment_definitions);
        out<<",\"attack_bonus\":";Array(out,a.attack_bonus);out<<'}';
    }
    out<<"],\"player_passives\":[";first=true;
    if(roster)for(const auto& entry:roster->Players()){
        if(!first)out<<',';
        first=false;
        out<<"{\"actor\":"<<entry.actor<<",\"source_index\":"<<entry.source_index<<",\"skills\":[";
        bool first_skill=true;
        for(const auto& skill:entry.model->Skills().Permanent()){
            if(!first_skill)out<<',';
            first_skill=false;
            out<<"{\"id\":"<<skill.id<<",\"context\":"<<skill.context
               <<",\"copied_scene_self\":"<<(skill.context_kind==portable::CombatSkillContextKind::copied_scene_self?"true":"false")
               <<",\"removed\":"<<(skill.tombstone?"true":"false")<<'}';
        }
        out<<"]}";
    }
    const auto timed=[&](auto actor,const auto& skills){
        if(!first)out<<',';
        first=false;
        out<<"{\"actor\":"<<actor<<",\"skills\":[";
        bool first_skill=true;
        for(const auto& skill:skills){
            if(!first_skill)out<<',';
            first_skill=false;
            out<<"{\"id\":"<<skill.id<<",\"context\":"<<skill.context
               <<",\"elapsed\":"<<skill.elapsed
               <<",\"removed\":"<<(skill.tombstone?"true":"false")<<'}';
        }
        out<<"]}";
    };
    out<<"],\"player_timed_skills\":[";first=true;
    if(roster)for(const auto& entry:roster->Players())timed(entry.actor,entry.model->Skills().Timed());
    out<<"],\"monster_timed_skills\":[";first=true;
    if(roster)for(std::size_t index=0;index<roster->Monsters().size();++index)
        timed(roster->MonsterActor(index),roster->Monsters()[index]->Skills().Timed());
    out<<"],\"tasks\":[";first=true;
    for(const auto& t:input.tasks){if(!first)out<<',';first=false;
        out<<"{\"task\":"<<t.task<<",\"actor\":"<<t.actor<<",\"ready\":"<<(t.ready?"true":"false")
           <<",\"enabled\":"<<(t.enabled?"true":"false")<<'}';}
    out<<"],\"models\":[";first=true;
    if(world)world->VisitRosterModels([&](portable::ICombatSceneModel& model,const portable::CombatBoundModelView& view){
        if(!first)out<<',';first=false;
        const auto state=model.Renderer().CaptureRuntimeState();
        out<<"{\"parent\":"<<view.parent<<",\"model\":"<<std::quoted(std::string(view.playback.ModelName()))
           <<",\"playback\":";view.playback.WriteReport(out,false);
        out<<",\"position\":";Array(out,view.position);out<<",\"instance_transform\":";Array(out,view.instance_transform);
        out<<",\"original_pose\":"<<(state.original_pose?"true":"false")<<",\"root\":";MatrixState(out,state.instance);
        out<<",\"hierarchy_frames\":";Array(out,state.hierarchy_frames);
        out<<",\"sampled_frames\":[";bool first_sample=true;for(const auto& frame:state.sampled_frames){
            if(!first_sample)out<<',';first_sample=false;Array(out,frame);}
        out<<"],\"frames\":[";bool first_frame=true;for(const auto& frame:state.native.indexed_frames){
            if(!first_frame)out<<',';first_frame=false;Frame(out,frame);}
        out<<"],\"hooks\":[";bool first_hook=true;
        for(const auto name:{"hook_LHWeapon","hook_RHWeapon"}){
            if(!first_hook)out<<',';first_hook=false;const auto index=portable::FindActorHookFrame(view.actor,name);
            out<<"{\"name\":"<<std::quoted(name)<<",\"frame_index\":";
            if(index)out<<*index;else out<<"null";
            out<<",\"frame\":";if(index && *index<state.native.indexed_frames.size())Frame(out,state.native.indexed_frames[*index]);else out<<"null";
            out<<'}';
        }
        out<<"],\"hands\":[";bool first_hand=true;
        if(view.resources)for(const auto& hand:view.resources->ObserveHands()){
            if(!first_hand)out<<',';first_hand=false;
            out<<"{\"right\":"<<(hand.right?"true":"false")<<",\"active\":"<<(hand.active?"true":"false")
               <<",\"alternate_resource\":"<<(hand.alternate_resource?"true":"false")
               <<",\"hook\":"<<std::quoted(hand.hook)<<",\"resource\":"<<std::quoted(hand.resource)
               <<",\"variant\":"<<std::quoted(hand.variant)<<",\"root\":";Frame(out,hand.root);out<<'}';
        }
        out<<"]}";
    });
    out<<"]}";
}
}
