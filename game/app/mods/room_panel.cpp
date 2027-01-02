#include "ui/game/ui_i18n.h"
#include "app/mods/room_panel.h"
#include "app/mods/room_wire.h"
#include "core/mods/room_file.h"
#include "core/session/game_session.h"
#include "core/session/room_lease.h"
#include "core/session/transient_stage.h"
#include "core/characters/actor_dff_source.h"
#include "core/characters/actor_playback.h"
#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include "app/mods/p0_bridge.h"
#include "app/mods/content_provider.h"
#include "app/mods/dev_provider.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "ui/game/dialog.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <map>
#include <numbers>
#include <optional>
#include <set>

namespace pal4::mods::room {
using namespace portable;
namespace {
using V=std::array<float,3>;
constexpr float rad=std::numbers::pi_v<float>/180.f;
struct Avatar {
    std::shared_ptr<Actor> actor;
    std::unique_ptr<ActorRenderer> model;
    ActorClipLease lease;
    std::vector<Matrix> frames;
    std::string skin,tag;
    V pos{};
    float yaw{},seconds{};
    int action=-1;
    void sample(ChapterHost& host,const J& spec,const J& p,const std::string& name,float dt,
                std::map<std::string,std::shared_ptr<Actor>>& actors){
        int index=p.at("actor").get<int>();
        const auto& slot=host.players.Slots().at(index);
        auto id=spec.at("models").at(index).get<std::string>();
        const auto variant=spec.at("variants").at(index).get<std::string>();
        if(slot.role.Text("RA_MODEL")==variant)id=variant;
        V target{p.at("x").get<float>(),p.at("y").get<float>(),p.at("z").get<float>()};
        float heading=p.at("yaw").get<float>();
        if(!model || skin!=id){
            auto& data=actors[id];
            if(!data)data=std::make_shared<Actor>(host.arena_source->ReadOriginalActorResource(
                "gamedata\\PALActor\\"+id+"\\",id,{},true));
            model.reset();lease.Reset();actor=data;
            auto next=host.scene_renderer->Backend().createActor();
            if(!next)throw std::runtime_error("no avatar renderer");
            next->Build(*actor);model=std::move(next);
            skin=id;pos=target;yaw=heading;action=-1;tag=name;
        }
        const float d=std::hypot(target[0]-pos[0],target[1]-pos[1],target[2]-pos[2]);
        const float blend=d>240?1.f:1-std::exp(-dt*21.f);
        for(int i=0;i<3;i++)pos[i]+=blend*(target[i]-pos[i]);
        yaw+=blend*std::remainder(heading-yaw,2*std::numbers::pi_v<float>);
        auto a=p.at("action").get<int>();
        if(a!=action){seconds=0;action=a;}else seconds+=dt;
        auto clip=[&](int n){
            const auto& key=spec.at("clips").at(n).get_ref<const std::string&>();
            for(int k=0;k<int(actor->clips.size());++k)if(!SDL_strcasecmp(actor->clips[k].name.c_str(),key.c_str()))return k;
            return -1;
        };
        int which=clip(a);if(which<0)which=clip(0);
        const auto& once=spec.at("once");
        const bool fixed=std::find(once.begin(),once.end(),a)!=once.end();
        lease.SampleFrames(*actor,which,seconds,frames,fixed?AnimationTimeMode::clamp:AnimationTimeMode::loop);
        model->SetInstanceMatrix(InstanceMatrix(pos,yaw/rad));model->SetFrames(frames);
    }
};
enum class Page {home,size,join,chat,relay};
enum class Cmd {toggle,create,join,choose,cancel,copy,paste,confirm,leave,chat,send,clear,relay};
struct Button {float x,y,w;std::string text;Cmd cmd;int capacity{};};
void backspace(std::string& s){
    if(s.empty())return;
    auto n=s.size()-1;while(n && (s[n]&0xc0)==0x80)--n;
    s.resize(n);
}
}
struct Panel::State {
    Rml::Context& context;
    std::string root;
    UiReader reader;
    std::shared_ptr<DrawOverlayView> overlay;
    std::optional<std::uint64_t> revision;
    std::optional<TextContent> source;
    J spec;
    Wire wire;
    Options options;
    std::string relayHost; // ephemeral player input; never exposed to the guest
    RoomLease lease;
    std::map<std::string,Avatar> avatars;
    std::map<std::string,std::shared_ptr<Actor>> models;
    std::map<std::string,std::string> names;
    std::deque<std::pair<Tick,std::string>> lines;
    bool visible{},expanded=true,startedInput{},focused=true,mouseHeld{},enabled{};
    std::set<SDL_FingerID> held;
    Page page=Page::home;
    std::string draft,notice,scene;
    Tick until{},last{};
    int submitted=-1;
    State(Rml::Context& c,const std::string& path,UiReader user):context(c),root(path),reader(std::move(user)){}
    ~State(){stop();}
    void clearModels(){
        if(roomLease==&lease)roomLease=nullptr;
        lease={};avatars.clear();models.clear();scene.clear();submitted=-1;
    }
    bool edit()const{return page==Page::join || page==Page::chat || page==Page::relay;}
    void change(Page to){
        if(startedInput)SDL_StopTextInput();
        startedInput=false;draft.clear();page=to;
        if(edit()){
            // On mobile an enabled text event stream does not imply a visible
            // keyboard. Stop an IME opened here even when events were enabled.
            // Do not close a keyboard already owned by another control.
            startedInput=SDL_IsTextInputActive()==SDL_FALSE ||
                (SDL_HasScreenKeyboardSupport() && !SDL_IsScreenKeyboardShown(SDL_GetKeyboardFocus()));
            SDL_StartTextInput();
        }
    }
    void status(std::string msg){notice=std::move(msg);until=SDL_GetTicks64()+4000;}
    void stop(){
        change(Page::home);wire.stop();relayHost.clear();lines.clear();names.clear();prior=nullptr;clearModels();
    }
    void load(){
        stop();source.reset();enabled=false;expanded=true;notice.clear();revision=contentRevision;
        auto file=GetContent("network/room");
        if(!file)return;
        spec=J::parse(file->text);validate(spec);
        auto lock=J::parse(DevRequest(R"({"op":"status"})")).at("lock");
        auto& caps=lock.at("capabilities");
        if(!lock.contains("saveBranch") || std::find(caps.begin(),caps.end(),"vk.network.room@1")==caps.end())return;
        const auto settings=lock.at("settings").value(file->package,J::object());
        options.edition=file->package+"/"+lock.at("packages").at(file->package).at("version").get<std::string>()+
            "/"+std::to_string(spec.at("edition").get<int>());
        options.address=settings.value("address",std::string());
        options.lan=settings.value("lan",false);
        if(!options.address.empty() && !localAddress(options.address))throw std::runtime_error("invalid LAN host");
        overlay=rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& f){f();},rmlui::BitmapSizing::explicit_scale);
        source=std::move(file);enabled=true;
    }
    J evaluate(int capacity,const std::string& text,const J& peers=J::array())const{
        J q={{"capacity",capacity},{"self",wire.self()},{"peers",peers},{"text",text}};
        J cmd={{"op","service.json"},{"api","room.policy"},{"owner",source->package},
               {"handler","policy"},{"version","^1.0.0"},{"value",std::move(q)}};
        auto result=J::parse(DevRequest(cmd.dump()));
        if(result.at("provider")!=source->package || result.value("generation",source->generation)!=source->generation)
            throw std::runtime_error("retired room policy");
        return result.at("result");
    }
    bool valid(const std::string& text)const{
        if(text.empty() || text.size()>480 || text.find('\0')!=text.npos)return false;
        return evaluate(wire.capacity(),text).at("chat")==true;
    }
    J local(ChapterHost& h){
        if(!visible)return nullptr;
        auto slot=h.players.Leader();
        auto& p=h.players.Slots().at(slot);
        auto clip=std::string_view(p.animation);
        if(h.player_actions)if(auto* playback=h.player_actions->Playback(slot))clip=playback->Action();
        int action=0;
        for(int i=0;i<7;i++)if(!SDL_strcasecmp(std::string(clip).c_str(),spec.at("clips").at(i).get_ref<const std::string&>().c_str()))action=i;
        return {{"scene",h.arena->description.world+"_"+h.arena->description.scene},{"actor",slot},{"action",action},
                {"x",p.position[0]},{"y",p.position[1]},{"z",p.position[2]},{"yaw",p.rotation[1]*rad}};
    }
    J prior=nullptr;
    void update(ChapterHost& h,Tick now){
        auto own=local(h);
        wire.step(now,own,[this](const auto& t){return valid(t);});
        auto peers=wire.peers();
        const auto prefix=spec.at("prefix").get<std::string>();
        if(!peers.empty() && peers!=prior){
            auto members=evaluate(wire.capacity(),"",peers).at("members");
            if(!members.is_array() || members.size()!=peers.size())throw std::runtime_error("room.members");
            names.clear();
            for(std::size_t i=0;i<peers.size();i++){
                const auto id=peers.at(i).at("id").get<std::string>();
                if(members.at(i).at("id")!=id)throw std::runtime_error("room.member identity");
                names[id]=prefix+display(id);
            }
        }
        prior=peers;
        for(auto& m:wire.drain()){
            lines.emplace_back(now,prefix+display(m.id)+"："+m.text);
            if(lines.size()>4)lines.pop_front();
        }
        if(!visible || !validPose(own) || !h.arena_source || !h.scene_renderer){clearModels();return;}
        const auto map=own.at("scene").get<std::string>();
        if(lease.owner!=&h || lease.context!=h.context_generation || scene!=map)clearModels();
        scene=map;lease.owner=&h;lease.context=h.context_generation;
        auto dt=std::min(.1f,(now-last)*.001f);last=now;
        std::set<std::string> shown;
        for(auto& peer:peers)if(peer.at("scene")==map){
            auto id=peer.at("id").get<std::string>();
            try{
                avatars[id].sample(h,spec,peer,names.at(id),dt,models);shown.insert(id);
            }catch(const std::exception&){avatars.erase(id);status(portable::i18n::Tr("vkmod.room.avatar"));}
        }
        std::erase_if(avatars,[&](const auto& p){return !shown.contains(p.first);});
        lease.draw=[this,&h]{
            if(!visible || !h.scene_ui.hud_visible || h.loading_visible || h.world_map.View().visible ||
                !h.application_states || h.application_states->CurrentStateId()!=1u || !h.controller.State().enabled ||
                h.story_choice.View().visible || (h.dialog && h.dialog->Visible()))return;
            SceneRenderQueue queue;ActorRenderOptions opts;opts.alpha_queue=&queue;
            for(auto& [id,a]:avatars)a.model->Render({},opts);
            if(!avatars.empty())queue.Flush();
            if(submitted!=int(avatars.size())){
                submitted=int(avatars.size());h.trace<<"network/room submitted="<<submitted<<std::endl;
            }
        };
        roomLease=&lease;
    }
#include "app/mods/room_menu.inc"
};
Panel::Panel(Rml::Context& c,const std::string& root,UiReader reader):s(std::make_unique<State>(c,root,std::move(reader))){}
Panel::~Panel()=default;
bool Panel::editing()const{return s->enabled && s->edit();}
void Panel::tick(ChapterHost& h,bool world){
    try{
        if(!s->revision || *s->revision!=contentRevision)s->load();
        if(!s->enabled)return;
        s->visible=world && s->focused && h.players.Prepared() && !h.loading_visible && !h.graphics_handoff &&
            !h.graphics_abandoned && !ChapterStage(h) && !h.world_map.View().visible && h.scene_ui.hud_visible;
        if(!s->visible && s->edit())s->change(Page::home);
        if(s->wire.active())s->update(h,SDL_GetTicks64());
    }catch(const std::exception& e){
        auto reason=std::string_view(e.what());
        s->stop();s->status(reason=="room.version"?portable::i18n::Tr("vkmod.room.version_mismatch"):reason=="room.full"?portable::i18n::Tr("vkmod.room.full"):reason=="room.relay"?portable::i18n::Tr("vkmod.room.relay_closed"):portable::i18n::Tr("vkmod.room.disconnected"));
        h.trace<<"network/room disconnected"<<std::endl;
    }
}
bool Panel::event(const SDL_Event& e,SDL_Window* w){return s->enabled && s->event(e,w);}
void Panel::draw(){if(s->enabled && s->visible)s->draw();}
}
