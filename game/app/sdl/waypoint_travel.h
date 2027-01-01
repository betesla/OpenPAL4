#pragma once
#include "core/mods/navigation_confirmation.h"
#include "core/resources/game_path.h"
#include "core/session/game_session.h"
#include <cmath>
#include <fstream>
#include <set>

namespace pal4::sdl_game {
namespace travel=mods::navigation;
class WaypointTravel {
    using Host=portable::ChapterHost;
    using Route=travel::Route;
    using Transit=travel::Transit;
    enum class Step { flight, zone, alternate };
    struct Arrival {
        std::size_t index{};
        Step step{};
        const Transit* edge{};
        std::uint64_t started{},stable{};
        unsigned depth{};
    };
    Host& h;
    const travel::Policy& policy;
    std::optional<Arrival> pending;
    std::set<std::string> destinations;
    bool refreshed{};
    std::uint64_t id{};

    bool unlocked(const std::string& world){
        using namespace portable;
        if(!refreshed){
            refreshed=true;
            destinations.clear();
            try{
                if(h.world_map_script.empty()){
                    std::ifstream input(ResolveOriginalPath(h.game_data+"/script.cpk"),std::ios::binary);
                    if(!input)throw std::runtime_error("worldMap archive missing");
                    PackageReader package(input);
                    h.world_map_script=package.Read("worldMap.csb");
                }
                ChapterWorldMap map;
                map.SetLayout({});
                auto globals=h.game_globals;
                map.Open({1,1},h.arena->description.world,globals,h.world_map_script);
                for(const auto& l:map.View().locations)if(l.enabled && l.state==1)destinations.emplace(l.name);
            }catch(const std::exception& e){h.trace<<"navigation flight unavailable: "<<e.what()<<std::endl;}
        }
        return destinations.contains(world);
    }
    void leaveVolume(){
        (void)h.controller.UpdateLocalFloatDisplayGate(false);
        if(h.scene_ui.jump_hint_visible){
            h.scene_ui.jump_hint_visible=false;
            h.scene_ui.progress_visible=false;
        }
        if(h.game_movement)h.game_movement->SuppressWallStage(false);
    }
    void place(const Route& r){
        if(!r.place || !h.game_placement || !h.player_rotation)throw std::runtime_error("landing unavailable");
        leaveVolume();
        h.game_placement->SetCurrent(r.at);
        h.player_rotation->SetCurrentAngle(r.yaw);
        h.trace<<"navigation landed "<<r.world<<'/'<<r.room<<" event="<<r.event<<" at="
               <<r.at[0]<<','<<r.at[1]<<','<<r.at[2]<<" yaw="<<r.yaw<<std::endl;
    }
    void push(const std::string& name,bool flight=false,const Route* local=nullptr){
        using namespace portable;
        if(!h.event_scripts || !h.game || !h.game_effect ||
           (h.game->Depth() && h.game->State()!=ScriptState::finished))
            throw std::runtime_error("scene script is not idle");
        std::string module=h.arena->description.world;
        const std::string declaration="void "+name+"()";
        if(flight){
            module="WorldMapArrival[Navigation:"+std::to_string(++id)+"]";
            h.game->LoadCsbInstance(module,"worldMap",h.world_map_script,DecodeGbk);
        }else h.event_scripts->LoadWorld(module);
        if(!h.game->HasFunction(module,declaration)){
            if(flight)h.game->UnloadModule(module);
            throw std::runtime_error("missing scene entry "+declaration);
        }
        if(flight){
            h.game_modules.insert(module);
            h.time_script_modules.insert(module);
        }
        // Push queues an unexecuted context and takes the ordinary scene recovery
        // checkpoint. Apply any local changes only after that checkpoint exists.
        if(local){
            const auto& c=local->command;
            if(c.item){
                EnsureChapterInventory(h);
                if(!h.property_catalog.contains(c.item))throw std::runtime_error("unknown navigation item");
            }
            if(c.clearTimer && !h.ui_countdown)throw std::runtime_error("countdown missing");
            if(!c.hide.empty() && !h.scene_events)throw std::runtime_error("scene event owner missing");
            if(local->place && (!h.game_placement || !h.player_rotation))throw std::runtime_error("placement missing");
        }
        if(h.event_scripts->Push(module,declaration)!=0)throw std::runtime_error("scene entry rejected "+declaration);
        leaveVolume();
        if(local){
            const auto& c=local->command;
            if(c.ensure){
                const auto count=h.inventory->Count(c.item);
                if(count<unsigned(c.ensure))h.inventory->Add(c.item,c.ensure-int(count));
            }
            if(!c.hide.empty())(void)h.scene_events->SetVisible(c.hide,false);
            if(c.clearTimer){h.ui_countdown->Clear();h.ui_countdown_expiry.reset();}
            if(local->place)place(*local);
            h.trace<<"navigation queued command="<<c.function
                   <<" countAfter="<<(c.item?h.inventory->Count(c.item):0u)
                   <<" clearTimer="<<c.clearTimer<<std::endl;
        }
        h.trace<<"navigation queued "<<module<<" "<<declaration<<std::endl;
    }
    void start(std::size_t index,const travel::Scene& scene,const Transit& edge,std::uint64_t now,unsigned depth){
        if(depth>8)throw std::runtime_error("transit limit");
        const auto& r=policy.routes.at(index);
        const bool alt=!edge.object.empty() && scene.visible(edge.object);
        push(alt?edge.alternateFunction:edge.function);
        if(edge.story || (scene.entryStory(r) && edge.function==r.entryFunction))return;
        pending=Arrival{index,alt?Step::alternate:Step::zone,&edge,now,0,depth};
    }
public:
    WaypointTravel(Host& host,const travel::Policy& data):h(host),policy(data){}
    void reset(){pending.reset();destinations.clear();refreshed=false;}
    bool busy()const{return pending.has_value();}
    travel::Scene scene(){
        refreshed=false;
        const auto& area=h.arena->runtime_scene.empty()?h.arena->description.scene:h.arena->runtime_scene;
        return {h.arena->description.world,area,h.game_globals,int(h.players.Leader()),
            [this](const std::string& name){
                if(h.scene_events)for(const auto& e:h.scene_events->States())if(e.name==name)return e.active;
                return false;
            },
            [this](const std::string& name){return h.scene_objects && h.scene_objects->IsVisible(name);},
            [this](const std::string& name){return unlocked(name);},
            [this](int item){EnsureChapterInventory(h);return h.inventory->Count(item);}};
    }
    std::optional<std::uint32_t> timer()const{
        if(!h.ui_countdown)return std::nullopt;
        return h.ui_countdown->Remaining();
    }
    void go(std::size_t index,std::uint64_t now){
        // Legacy callers may only initiate ordinary unprompted travel.
        dispatch(index,now,std::nullopt,0);
    }
    void dispatch(std::size_t index,std::uint64_t now,const std::optional<travel::Decision>& accepted,
            std::uint64_t revision){
        const auto s=scene();
        const auto& r=policy.routes.at(index);
        if(accepted || travel::needsDecision(s,r)){
            if(!accepted || !accepted->allows(r,index,s,h.scene_load_generation,revision,timer()))
                throw std::runtime_error("waypoint confirmation missing or expired");
            h.trace<<"navigation confirmed row="<<index<<" command="<<r.command.function
                   <<" countBefore="<<accepted->items<<" clearTimer="<<r.command.clearTimer<<std::endl;
        }
        if(s.local(r)){
            if(!r.command.function.empty())push(r.command.function,false,&r);
            else place(r);
        }else if(auto* edge=policy.next(s,r)){
            start(index,s,*edge,now,1);
        }else if(policy.flight(s,r)){
            push(r.destination(),true);
            if(r.notice.empty() || !r.via.empty() || s.entryStory(r))
                pending=Arrival{index,Step::flight,nullptr,now,0,1};
        }else throw std::runtime_error("destination no longer eligible");
    }
    void tick(bool ready,std::uint64_t now){
        if(!pending)return;
        if(now-pending->started>30000){pending.reset();h.trace<<"navigation transit expired"<<std::endl;return;}
        if(!ready){pending->stable=0;return;}
        const auto s=scene();
        const auto& r=policy.routes.at(pending->index);
        const auto* t=pending->edge;
        const bool alternate=pending->step==Step::alternate;
        const bool flight=pending->step==Step::flight;
        const bool through=t && !t->through.empty() && travel::sameRoom(s.room,t->through) &&
            s.world==(t->intermediate.empty()?t->world:t->intermediate);
        const auto* next=flight && s.world==r.destination()?policy.next(s,r):nullptr;
        if(!s.eligible(r)){pending.reset();return;}
        if(alternate ? s.world!=t->source || !travel::sameRoom(s.room,t->alternateRoom) :
           !through && !next && !s.here(r)){pending->stable=0;return;}
        const auto& spawn=flight?r.spawn:alternate?t->alternateSpawn:t->spawn;
        const auto& p=h.players.Slots()[h.players.Leader()].position;
        const auto distance=std::hypot(p[0]-spawn[0],p[1]-spawn[1],p[2]-spawn[2]);
        if(distance>6.f){pending->stable=0;return;}
        if(!pending->stable){pending->stable=now;return;}
        if(now-pending->stable<350)return;
        const auto a=*pending;
        pending.reset();
        if(alternate){
            push(t->function);
            pending=Arrival{a.index,Step::zone,t,now,0,a.depth};
        }else if(next)start(a.index,s,*next,now,a.depth+1);
        else if(through){
            if(!r.notice.empty())push(t->then);
            else if(const auto* last=policy.next(s,r))start(a.index,s,*last,now,a.depth+1);
            else throw std::runtime_error("unavailable continuation");
        }else if(s.local(r) && r.place)place(r);
    }
};
}
