#pragma once
#include "core/session/field_guidance.h"
#include "core/session/game_session.h"
#include "core/mods/local_path.h"

namespace pal4::sdl_game {
class GroundGuidance final : public portable::FieldGuidance {
    using Host=portable::ChapterHost;
    using Point=mods::navigation::Point;
    using Path=mods::navigation::LocalPath;
    Host& h;
    const mods::navigation::Click& cfg;
    std::unique_ptr<portable::SceneCollision> collision;
    std::optional<Path> search;
    std::vector<Point> route;
    std::optional<Point> angles;
    Point goal{};
    float radius{},height{},held{},spent{},stall{};
    std::uint64_t generation{};
    unsigned leader{},replans{};
    bool active{};
    static float gap(const Point& a,const Point& b){return mods::navigation::distance(a,b);}
    std::optional<Point> probe(Point from,const Point& to){
        const float length=gap(from,to);
        if(length<.001f)return from;
        const int count=std::max(1,int(std::ceil(length/std::max(3.f,radius*.9f))));
        const auto stepX=(to[0]-from[0])/count,stepZ=(to[2]-from[2])/count;
        for(int i=0;i<count;++i){
            std::array<float,4> upper{from[0],from[1]+height*.625f,from[2],radius+1.f};
            std::array<float,4> lower{from[0],from[1]+height*.375f,from[2],radius+1.f};
            Point step{stepX,0.f,stepZ};
            collision->Resolve(upper,lower,step,h.players.ActorIdentity(leader));
            if(std::hypot(step[0]-stepX,step[2]-stepZ)>.2f)return {};
            from[0]+=stepX;from[2]+=stepZ;
            const auto ground=h.game_movement->ProbeFloor(from,height*.35f,height*.53f);
            if(!ground)return {};
            from[1]=ground->position[1];
        }
        return from;
    }
    void finish(const char* reason){
        h.trace<<"navigation walk "<<reason<<" replans="<<replans<<" seconds="<<spent<<std::endl;
        cancel();
    }
    void plan(const Point& pos){
        route.clear();
        collision=h.scene_collision->SnapshotForDiagnostic(6u);
        search.emplace(pos,goal,std::max(6.f,1.4f*radius));
        ++replans;stall=0;
    }
    bool step(float dt){
        if(!active && !held)return false;
        if(!h.game_camera || !h.game_movement || !h.scene_collision || generation!=h.scene_load_generation ||
           leader!=h.players.Leader() || !h.game || (h.game->Depth() && h.game->State()!=portable::ScriptState::finished)){
            cancel();return false;
        }
        if(cfg.lock)angles=h.game_camera->Pose().angles;
        if(!active){
            held=std::max(0.f,held-dt);
            return false;
        }
        spent+=dt;
        if(cfg.timeout && spent*1000.f>=float(cfg.timeout)){finish("timeout");return false;}
        const auto pos=h.players.Slots()[leader].position;
        if(gap(pos,goal)<=std::max(.01f,float(cfg.radius))){
            const bool sameLayer=std::abs(goal[1]-pos[1])<=std::max(1.f,height*.15f);
            finish(sameLayer?"arrived":"other-floor");
            if(sameLayer && cfg.lock){held=cfg.hold*.001f;angles=h.game_camera->Pose().angles;}
            return false;
        }
        if(search){
            const auto state=search->tick([this](Point a,Point b){return probe(a,b);},route);
            if(state==Path::Status::waiting)return false;
            collision.reset();search.reset();
            if(state==Path::Status::blocked){finish("no-path");return false;}
        }
        while(route.size()>1 && gap(pos,route.back())<1.f)route.pop_back();
        if(route.empty()){finish("no-path");return false;}
        const auto next=route.back();
        const auto d=gap(pos,next);
        const auto speed=h.controller.State().input.speed;
        if(speed<=0 || d<.001f){finish("no-motion");return false;}
        const float elapsed=dt*cfg.tenths*.1f;
        if(!(elapsed>0))return false;
        velocityLimit=d/elapsed;
        const bool moved=h.free_movement->AdvanceKeyboard({(next[0]-pos[0])/d,0.f,(next[2]-pos[2])/d},elapsed);
        velocityLimit=0;
        const auto after=h.players.Slots()[leader].position;
        const auto progress=d-gap(after,next);
        if(!moved || progress<std::min(d,elapsed*speed)*.05f)stall+=dt;
        else stall=0;
        if(stall>=.08f){
            if(!cfg.detour || replans>=3)finish("obstacle");
            else plan(after);
        }
        return moved;
    }
public:
    GroundGuidance(Host& host,const mods::navigation::Click& settings):h(host),cfg(settings){}
    ~GroundGuidance()override{if(current==this)current=nullptr;}
    void cancel()noexcept override{
        collision.reset();search.reset();route.clear();angles.reset();active=false;held=velocityLimit=0;
        if(current==this)current=nullptr;
    }
    bool advance(Host& host,float elapsed)override{
        if(&host!=&h)return false;
        try{return step(elapsed);}
        catch(const std::exception& e){finish(e.what());return false;}
    }
    void after(){
        if(!angles){if(!held && !active && current==this)current=nullptr;return;}
        const auto wanted=*angles;
        angles.reset();
        if(h.game_camera && h.game && h.controller.State().enabled && generation==h.scene_load_generation &&
           (!h.game->Depth() || h.game->State()==portable::ScriptState::finished) &&
           !(h.camera_tracks && (h.camera_tracks->Playing() || h.camera_tracks->Waiting()))){
            const auto now=h.game_camera->Pose().angles;
            const auto a=std::remainder(wanted[0]-now[0],360.f);
            const auto b=std::remainder(wanted[1]-now[1],360.f);
            if(std::abs(a)+std::abs(b)>.0001f)h.game_camera->Orbit(a,b,0);
        }
    }
    void aim(float x,float y){
        cancel();
        if(!h.game_camera || !h.game_movement || !h.scene_collision || !h.height ||
           !(x>=0 && x<=1 && y>=0 && y<=1))return;
        const auto camera=h.game_camera->RenderPose(float(h.width)/h.height,0,
            portable::GameCameraFit::preserve_vertical_widescreen);
        Point start{},end{};
        for(unsigned i=0;i<3;++i){
            const auto d=camera.at[i]+(1-2*x)*camera.viewWindow[0]*camera.right[i]+(1-2*y)*camera.viewWindow[1]*camera.up[i];
            start[i]=camera.eye[i]+camera.nearPlane*d;
            end[i]=camera.eye[i]+camera.farPlane*d;
        }
        const auto hit=h.game_movement->ActiveChild()<2?h.game_movement->SweepFloor(start,end):
            portable::ClosestFloorSegment(h.DisplayedCollision().floor,start,end);
        if(!hit){h.trace<<"navigation walk no-floor"<<std::endl;return;}
        leader=h.players.Leader();
        const auto& slot=h.players.Slots()[leader];
        if(!slot.actor)return;
        const auto sphere=ActorBindSphere(*slot.actor);
        if(!sphere)return;
        height=(*sphere)[3]*2.f;
        radius=h.controller.State().collision_radius;
        goal=hit->position;
        generation=h.scene_load_generation;
        replans=0;spent=stall=0;
        if(cfg.detour){
            collision=h.scene_collision->SnapshotForDiagnostic(6u);
            const auto& pos=slot.position;
            const auto d=std::max(1.f,gap(pos,goal));
            const auto a=std::min(1.f,12.f*std::max(3.f,radius)/d);
            if(!probe(pos,{pos[0]+(goal[0]-pos[0])*a,pos[1],pos[2]+(goal[2]-pos[2])*a})){
                search.emplace(pos,goal,std::max(6.f,1.4f*radius));++replans;
            }else collision.reset();
        }
        if(!search)route.push_back(goal);
        active=true;current=this;
        h.trace<<"navigation walk goal="<<goal[0]<<','<<goal[1]<<','<<goal[2]<<" actor="<<leader<<std::endl;
    }
};
}
