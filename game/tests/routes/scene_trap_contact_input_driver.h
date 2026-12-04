#pragma once

#include "../../app/sdl/mainline_waypoint_input.h"
#include "core/session/game_session.h"
#include <SDL.h>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace pal4::sdl_game {
// Runs on live observations only. Ordinary camera-relative axes flow through
// the caller's normal movement path; C is sent through the SDL keyboard queue.
class SceneTrapContactInputDriver final {
    using Axes=pal4::graphics::test::MainlineInput;
    using Waypoints=pal4::graphics::test::MainlineWaypointInput;
    using Point=std::array<float,3>;
    enum class Phase {approach,wait_cast,retreat,passed,failed};
    SDL_Window* window_;
    Waypoints approach_,retreat_;
    std::ofstream receipt_;
    Phase phase_{Phase::approach};
    std::optional<Point> origin_,cast_,trap_;
    std::size_t baseline_{};
    unsigned frame_{},cast_frame_{};
    bool hit_{},recovered_{};
    static constexpr std::string_view kTarget="m01-02-01";

    static float Planar(const Point& a,const Point& b){return std::hypot(a[0]-b[0],a[2]-b[2]);}
    static void PointJson(std::ostream& out,const Point& p){out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';}
    void Write(std::string_view event,const Point& leader,const Point& target,float limit=0,float elapsed=0) {
        receipt_<<"{\"event\":"<<std::quoted(event)<<",\"frame\":"<<frame_<<",\"monster\":"<<std::quoted(kTarget)
                <<",\"leader\":";PointJson(receipt_,leader);
        receipt_<<",\"monster_position\":";PointJson(receipt_,target);
        receipt_<<",\"trap_position\":";if(trap_)PointJson(receipt_,*trap_);else receipt_<<"null";
        receipt_<<",\"monster_distance_to_player\":"<<Planar(leader,target)
                <<",\"status_limit\":"<<limit<<",\"status_elapsed\":"<<elapsed<<"}\n"<<std::flush;
        if(!receipt_)throw std::runtime_error("trap contact receipt write failed");
    }
    Axes Fail(std::string_view reason,const Point& p={},const Point& target={}) {
        phase_=Phase::failed;Write(reason,p,target);return {};
    }
    void SendCast() {
        SDL_Event key{};key.type=SDL_KEYDOWN;key.key.windowID=SDL_GetWindowID(window_);
        key.key.state=SDL_PRESSED;key.key.keysym.sym=SDLK_c;key.key.keysym.scancode=SDL_SCANCODE_C;
        if(SDL_PushEvent(&key)!=1)throw std::runtime_error("trap contact C press rejected");
        key.type=SDL_KEYUP;key.key.state=SDL_RELEASED;
        if(SDL_PushEvent(&key)!=1)throw std::runtime_error("trap contact C release rejected");
    }
    static Axes Navigate(Waypoints& route,const portable::ChapterHost& h,const Point& p) {
        const auto pose=h.game_camera->Pose();
        return route.SampleCamera(p[0],p[2],pose.right,pose.forward);
    }
public:
    SceneTrapContactInputDriver(SDL_Window* window,std::istream& approach,std::istream& retreat,const std::string& directory)
        :window_(window),approach_(approach),retreat_(retreat),
         receipt_(directory+"/scene-trap-contact.jsonl",std::ios::trunc) {
        if(!window_ || !receipt_)throw std::runtime_error("trap contact test owner unavailable");
    }
    bool Done() const noexcept{return phase_==Phase::passed || phase_==Phase::failed;}
    bool Success() const noexcept{return phase_==Phase::passed;}
    Axes Sample(portable::ChapterHost& h,bool ready,bool combat_pending) {
        if(Done())return {};
        if(combat_pending)return Fail("combat_handoff_before_trap_verification");
        if(++frame_>900u)return Fail("trap_contact_timeout");
        if(!ready)return {};
        if(!h.arena || h.arena->description.world!="M01" || h.arena->description.scene!="1" ||
           h.game_globals[0]!=10600 || !h.monster_scene_runtime || !h.monster_scene_runtime->ActorsBound() ||
           !h.arena_skill_state || !h.scene_renderer || !h.game_camera || h.players.Leader()!=0u)
            return Fail("original_m01_contact_fixture_unavailable");
        auto& runtime=*h.monster_scene_runtime;
        const auto& player=h.players.Slots()[0];const auto& leader=player.position;
        portable::MonsterSceneActor* target=nullptr;
        for(std::size_t i=0;i<runtime.ActorCount();++i){
            auto& actor=runtime.Actor(i);
            if(runtime.Monsters().Source(actor.Handle()).name==kTarget)target=&actor;
        }
        if(!target)return Fail("named_monster_not_bound",leader);
        const auto position=runtime.Monsters().MotionTransform(target->Handle()).position;
        const auto& words=target->State().words;
        const auto range=h.controller.State().collision_radius+std::bit_cast<float>(words[0xdcu/4u]);
        const auto distance=Planar(leader,position);
        const bool pursuing=words[0x6e4u/4u]==h.players.ActorIdentity(0) && words[0x6e0u/4u]==1u;
        if(distance<=range+8.f)return Fail("unsafe_monster_proximity",leader,position);
        if(!origin_){
            if(player.role.Number("ROLE_ID")!=1001u || player.progress.rage!=60 ||
               Planar(leader,{513.444f,42.f,368.390f})>12.f ||
               std::abs(std::remainder(player.rotation[1]-204.929f,360.f))>3.f)
                return Fail("unexpected_trap_start",leader,position);
            origin_=leader;
            baseline_=h.scene_renderer->DynamicWorldActorCount();
            Write("approach_started",leader,position);
        }
        if(phase_==Phase::approach){
            if(Planar(leader,*origin_)>=45.f && pursuing && distance>=80.f && distance<=120.f){
                cast_=leader;cast_frame_=frame_;phase_=Phase::wait_cast;
                Write("cast_queued",leader,position);SendCast();return {};
            }
            if(pursuing && distance<80.f)return Fail("monster_crossed_cast_band",leader,position);
            return Navigate(approach_,h,leader);
        }
        bool active_trap=false;
        (void)h.arena_skill_state->VisitObjects([&](const auto& record,std::uint32_t address){
            if(record.kind==0u && record.active && cast_ && Planar(record.position,*cast_)<=5.f &&
               std::abs(record.position[1]-(*cast_)[1])<=5.f){
                const auto actor=h.arena_skill_state->ActorForRecord(address);
                if(actor && h.scene_renderer->HasDynamicWorldActor(*actor)){
                    active_trap=true;trap_=record.position;
                }
            }
            return 1u;
        });
        if(phase_==Phase::wait_cast){
            if(!active_trap){
                if(frame_-cast_frame_>12u)return Fail("c_did_not_create_trap",leader,position);
                return {};
            }
            if(player.progress.rage!=45 || h.scene_renderer->DynamicWorldActorCount()!=baseline_+1u)
                return Fail("trap_cost_or_world_actor_mismatch",leader,position);
            phase_=Phase::retreat;Write("trap_created",leader,position);
        }
        if(!hit_ && !active_trap && words[0x730u/4u]==1u && trap_){
            const auto limit=std::bit_cast<float>(words[0x734u/4u]);
            const auto elapsed=std::bit_cast<float>(words[0x738u/4u]);
            const auto radial=std::hypot(Planar(position,*trap_),position[1]-(*trap_)[1]);
            if(limit!=5.f || !(elapsed>=0.f && elapsed<5.f) || radial>40.5f || Planar(leader,*trap_)<20.f)
                return Fail("trap_contact_state_mismatch",leader,position);
            hit_=true;Write("monster_trap_contact",leader,position,limit,elapsed);
        }
        const auto axes=Navigate(retreat_,h,leader);
        if(hit_ && !recovered_ && words[0x730u/4u]==0u){
            const auto elapsed=std::bit_cast<float>(words[0x738u/4u]);
            if(elapsed!=5.f || !retreat_.Finished())
                return Fail("monster_recovered_before_retreat_or_timer",leader,position);
            recovered_=true;Write("monster_trap_recovered",leader,position,5.f,elapsed);
        }
        if(recovered_ && h.scene_renderer->DynamicWorldActorCount()==baseline_){
            phase_=Phase::passed;Write("contact_retreat_and_recovery_verified",leader,position);return {};
        }
        return axes;
    }
};
}
