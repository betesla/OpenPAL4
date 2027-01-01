#include "actor_snapshot.h"
#include "p0_bridge.h"
#include "core/mods/input_action.h"
#include "core/combat/combat_model_binding.h"
#include "core/scene/scene_npcs.h"
#include "core/session/actor_lease.h"
#include "core/session/game_session.h"
#include "render/vulkan/vulkan_render_device.h"
#include "ui/game/dialog.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <numbers>
#include <set>

namespace pal4::mods::actors {
namespace {
using namespace portable;
struct Extra {
    std::string owner,role,model;
    Point position;
    std::vector<Transform> pose;
    const void* identity{}; // used for local comparison only; never crosses the ABI
};
struct Ref {
    std::string kind,role,model,handle;
    std::size_t slot{};
    Point position{};
    const void* identity{};
};
struct State {
    Host* host{};
    std::uint64_t context{},revision{};
    std::map<std::string,Ref> current;
    std::map<std::string,std::set<std::string>> hidden;
    std::map<std::string,Extra> guests;
    std::map<std::size_t,Extra> battle;
    std::string lastInset;
    bool inCombat{};
};
thread_local State bank;
thread_local std::uint64_t nextHandle{};
void bind(Host& h){
    if(bank.host==&h && bank.revision==contentRevision && bank.context==h.context_generation)return;
    reset();
    bank.host=&h;bank.context=h.context_generation;bank.revision=contentRevision;
    actorPresentation.owner=&h;actorPresentation.context=h.context_generation;
}
bool invisible(const std::string& handle){
    for(const auto& [owner,handles]:bank.hidden)if(handles.contains(handle))return true;
    return false;
}
std::string label(const std::string& raw){
    try{(void)Json(raw).dump();return raw;}
    catch(const Json::exception&){try{return DecodeGbk(raw);}catch(...){return {};}}
}
void refresh(Host& h){
    bind(h);
    std::map<std::string,Ref> next;
    auto add=[&](const std::string& key,Ref ref){
        const auto old=bank.current.find(key);
        if(old!=bank.current.end() && old->second.identity==ref.identity &&
           old->second.model==ref.model && old->second.role==ref.role)ref.handle=old->second.handle;
        else ref.handle="a:"+std::to_string(bank.context)+":"+std::to_string(++nextHandle);
        next.emplace(key,std::move(ref));
    };
    if(h.players.Prepared()){
        std::size_t i=0;
        for(const auto& player:h.players.Slots()){
            if(player.active && player.actor)
                add("p"+std::to_string(i),{"player",std::to_string(int(player.role.Number("ROLE_ID"))),
                    label(player.role.Text("RA_MODEL")),{},i,player.position,player.actor.get()});
            ++i;
        }
    }
    if(h.scene_npcs){
        std::size_t i=0;
        for(const auto& npc:h.scene_npcs->States()){
            if(npc.active && !npc.name.empty() && h.scene_npcs->Drawable(i))
                add("n"+std::to_string(i),{"npc",label(npc.name),label(npc.resource),{},i,npc.position,
                    &h.scene_npcs->ActorForNpc(i)});
            ++i;
        }
    }
    for(auto& [slot,u]:bank.battle)add("b"+std::to_string(slot),{"battle",u.role,u.model,{},slot,u.position,u.identity});
    std::size_t slot=0;
    for(auto& [key,u]:bank.guests)add(key,{"guest",u.role,u.model,{},slot++,u.position,&u});
    bank.current.swap(next);
}
float distance2(Point a,Point b){
    float d=0;
    for(int i=0;i<3;++i)d+=(a[i]-b[i])*(a[i]-b[i]);
    return d;
}
Point unit(Point v){
    float n=std::sqrt(distance2(v,{}));
    if(!std::isfinite(n) || n<.0001f)throw std::invalid_argument("degenerate viewport");
    for(auto& e:v)e/=n;
    return v;
}
std::vector<Transform> pose(Host& h,const std::string& key,const Ref& ref){
    const auto i=ref.slot;
    if(ref.kind=="guest")return bank.guests.at(key).pose;
    if(ref.kind=="battle")return bank.battle.at(i).pose;
    std::vector<Transform> frames;
    Transform root;
    if(ref.kind=="npc"){
        h.scene_npcs->SampleFrames(i,frames);
        root=h.scene_npcs->Model(i);
    }else{
        const auto& slot=h.players.Slots().at(i);
        root=InstanceMatrix(slot.position,slot.rotation);
        if(h.player_actions && h.player_actions->Playback(i))h.player_actions->SampleFrames(i,frames);
        else if(h.controller.State().actor && *h.controller.State().actor==i)frames=h.player_pose_frames;
    }
    for(auto& f:frames)f=MultiplyActorMatrices(root,f);
    return frames;
}
}
void reset(){actorPresentation={};bank={};}
void tick(Host& h){
    bind(h);
    actorPresentation.inset={};
    if(!bank.inCombat)bank.battle.clear();
    bank.inCombat=false;
    if(!bank.hidden.empty())refresh(h);
}
void publish(Host& h,const std::string& owner,const std::string& role,const std::string& model,
             Point position,std::span<const Transform> bones){
    bind(h);
    const auto key="g"+owner+":"+role;
    if(owner.empty() || role.empty() || bones.size()>1024 || (bank.guests.size()>=64 && !bank.guests.contains(key)))
        throw std::invalid_argument("actor registration budget");
    bank.guests[key]={owner,role,model,position,{bones.begin(),bones.end()}};
}
void combat(Host& h,std::span<const portable::CombatBoundModelView> models){
    bind(h);
    bank.inCombat=true;
    bank.battle.clear();
    for(const auto& v:models){
        if(bank.battle.size()>=64)break;
        Extra e{"",std::to_string(v.parent),std::string(v.playback.ModelName()),v.position,{},&v.actor};
        if(h.players.Prepared())for(const auto& p:h.players.Slots()){
            auto& name=p.role.Text("RA_MODEL");
            if(!name.empty() && e.model.starts_with(name)){e.role=std::to_string(int(p.role.Number("ROLE_ID")));break;}
        }
        v.playback.SampleFrames(e.pose);
        for(auto& f:e.pose)f=MultiplyActorMatrices(v.instance_transform,f);
        bank.battle.emplace(v.parent,std::move(e));
    }
}
Json snapshot(Host& h){
    refresh(h);
    Json actors=Json::array();
    std::vector<const Ref*> list;
    for(const auto& [key,ref]:bank.current)list.push_back(&ref);
    Point target=h.game_camera?h.game_camera->Pose().target:Point{};
    std::stable_sort(list.begin(),list.end(),[&](const Ref* a,const Ref* b){
        if((a->kind=="npc")!=(b->kind=="npc"))return b->kind=="npc";
        return distance2(a->position,target)<distance2(b->position,target);
    });
    for(auto* r:list){
        if(actors.size()>=96)break;
        actors.push_back({{"handle",r->handle},{"kind",r->kind},{"role",r->role},{"model",r->model},
            {"position",r->position},{"slot",r->slot},{"visible",!invisible(r->handle)}});
    }
    return {{"actors",std::move(actors)},{"context",bank.context},{"target",target},{"truncated",list.size()>96},
            {"speaker",h.dialog && h.dialog->Visible()?label(h.dialog->View().portrait.member):""}};
}
Json sample(Host& h,const Json& requests){
    if(!requests.is_array() || requests.size()>32)throw std::invalid_argument("pose batch budget");
    refresh(h);
    std::map<std::string,std::vector<Transform>> sampled;
    auto results=Json::array();
    for(const auto& q:requests){
        const auto token=q.at("handle").get<std::string>();
        auto row=std::find_if(bank.current.begin(),bank.current.end(),[&](auto& pair){return pair.second.handle==token;});
        if(row==bank.current.end() || !q.at("bone").is_number_integer() || q.at("bone")<0 || q.at("bone")>4095)
            throw std::invalid_argument("stale actor or invalid bone");
        if(!sampled.contains(token))sampled.emplace(token,pose(h,row->first,row->second));
        const auto bone=q.at("bone").get<unsigned>();
        const auto& m=sampled.at(token).at(bone);
        results.push_back({{"handle",token},{"bone",bone},{"position",Point{m[12],m[13],m[14]}},{"matrix",m}});
    }
    return results;
}
void release(const std::string& owner){
    bank.hidden.erase(owner);
    std::erase_if(bank.guests,[&](const auto& pair){return pair.second.owner==owner;});
    if(bank.hidden.empty())actorPresentation.hidden={};
}
void lease(Host& h,const std::string& owner,const Json& handles){
    refresh(h);
    if(owner.empty() || !handles.is_array() || handles.size()>32)throw std::invalid_argument("visibility budget");
    std::set<std::string> next;
    for(const auto& id:handles){
        const auto token=id.get<std::string>();
        auto row=std::find_if(bank.current.begin(),bank.current.end(),[&](auto& pair){
            const auto& ref=pair.second;
            return ref.handle==token && (ref.kind=="player" || ref.kind=="npc");
        });
        if(row==bank.current.end())throw std::invalid_argument("visibility lease: unknown instance");
        next.insert(token);
    }
    bank.hidden[owner]=std::move(next);
    actorPresentation.hidden=[](bool npc,std::size_t i){
        const auto it=bank.current.find((npc?"n":"p")+std::to_string(i));
        return it!=bank.current.end() && invisible(it->second.handle);
    };
}
std::string action(const SDL_Event& e,const Json& bindings,int width,int height){
    if(!bindings.is_array() || bindings.size()>32)return {};
    const bool key=e.type==SDL_KEYDOWN && !e.key.repeat;
    const bool touch=e.type==SDL_FINGERDOWN;
    const bool click=e.type==SDL_MOUSEBUTTONDOWN && e.button.which!=SDL_TOUCH_MOUSEID &&
                     e.button.button==SDL_BUTTON_LEFT && width>0 && height>0;
    if(!key && !touch && !click)return {};
    const float x=touch?e.tfinger.x:(click?float(e.button.x)/width:0);
    const float y=touch?e.tfinger.y:(click?float(e.button.y)/height:0);
    return ResolveAction(bindings,key,x,y,[&](const std::string& name){
        return e.key.keysym.sym!=SDLK_UNKNOWN && SDL_GetKeyFromName(name.c_str())==e.key.keysym.sym;
    });
}
bool viewport(Host& h,const std::string& owner,const Json& request){
    bind(h);
    if(owner.empty() || actorPresentation.inset || !h.scene_renderer || !h.width || !h.height ||
       h.graphics_handoff || h.graphics_abandoned || std::getenv("PAL4_MOD_NO_INSET"))return false;
    const auto rect=request.at("rect").get<std::array<float,4>>();
    const auto fov=request.value("fov",55.f);
    for(float n:rect)if(!std::isfinite(n) || n<0 || n>1)return false;
    if(rect[0]+rect[2]>1 || rect[1]+rect[3]>1 || rect[2]*rect[3]>.25f ||
       rect[2]<.05f || rect[3]<.05f || fov<10 || fov>120)return false;
    RenderCamera camera;
    camera.eye=request.at("eye").get<Point>();
    const auto target=request.at("target").get<Point>();
    for(int i=0;i<3;++i)camera.at[i]=target[i]-camera.eye[i];
    if(distance2(target,camera.eye)<.001f || std::hypot(camera.at[0],camera.at[2])<.001f)return false;
    camera.at=unit(camera.at);
    camera.right=unit({camera.at[2],0,-camera.at[0]});
    const auto flat=std::hypot(camera.at[0],camera.at[2]);
    camera.up={-camera.at[1]*camera.at[0]/flat,flat,-camera.at[1]*camera.at[2]/flat};
    camera.viewWindow[1]=std::tan(fov*std::numbers::pi_v<float>/360);
    camera.viewWindow[0]=camera.viewWindow[1]*float(h.width)*rect[2]/(h.height*rect[3]);
    refresh(h);
    std::vector<std::pair<float,std::pair<bool,std::size_t>>> subjects;
    for(const auto& [key,r]:bank.current){
        if((r.kind!="npc" && r.kind!="player") || invisible(r.handle))continue;
        auto index=r.kind=="npc"?h.scene_npcs->States()[r.slot].actor:r.slot;
        subjects.push_back({distance2(target,r.position),{r.kind=="player",index}});
    }
    if(subjects.empty())return false;
    std::sort(subjects.begin(),subjects.end());
    if(subjects.size()>8)subjects.resize(8);
    actorPresentation.inset=[camera,rect,subjects=std::move(subjects),owner](Host& s){
        auto& renderer=*s.scene_renderer;
        auto drawn=vulkan::DrawInset(renderer.Backend().device(),camera,rect,[&]{
            for(auto& [distance,actor]:subjects)renderer.DrawInsetActor(actor.first,actor.second);
        });
        if(drawn && owner!=bank.lastInset){
            bank.lastInset=owner;
            s.trace<<"viewport.request owner="<<owner<<" actors="<<subjects.size()<<" area="<<rect[2]*rect[3]<<std::endl;
        }
    };
    return true;
}
}
