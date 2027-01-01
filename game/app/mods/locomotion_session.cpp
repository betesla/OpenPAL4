#include "locomotion_session.h"
#include "locomotion_rig.h"
#include "app/mods/dev_provider.h"
#include "app/mods/p0_bridge.h"
#include "core/extensions/locomotion/channel.h"
#include "core/extensions/locomotion/stairs.h"
#include "core/extensions/locomotion/support.h"
#include "core/session/game_session.h"
#include "core/session/cg.h"
#include "core/session/transient_stage.h"
#include "ui/game/dialog.h"
#include <cctype>
#include <ostream>

namespace pal4::mods::locomotion {
namespace {
using Host=portable::ChapterHost;
bool freeScene(Host& h){
    return h.game && h.arena && ChapterWorldReady(h) && h.players.Prepared() &&
        h.scene_renderer && h.application_states && h.application_states->CurrentStateId()==1u &&
        h.controller.Initialized() && h.controller.State().enabled && h.controller.State().actor &&
        !h.loading_visible && !h.graphics_handoff && !h.graphics_abandoned && !h.save_point_active &&
        !ChapterStage(h) && h.scene_ui.hud_visible && h.scene_ui.game_state!=10 && h.scene_ui.game_state!=2 &&
        !h.story_choice.View().visible && !h.world_map.View().visible && !h.trade.View().visible &&
        !h.quest_dialog.Visible() && !h.sliding_puzzle.visible() && !h.jigsaw_puzzle.visible() &&
        !(h.scene_cg && h.scene_cg->Active()) &&
        !(h.camera_tracks && (h.camera_tracks->Playing() || h.camera_tracks->Waiting())) &&
        (!h.game->Depth() || h.game->State()==portable::ScriptState::finished) && !(h.dialog && h.dialog->Visible());
}
Vec read(const portable::Matrix& a,unsigned k){return {a[k],a[k+1],a[k+2]};}
Matrix unpack(const portable::Matrix& a){
    Matrix m;m.right=read(a,0);m.up=read(a,4);m.at=read(a,8);m.pos=read(a,12);return m;
}
void write(portable::Matrix& a,const Matrix& m){
    auto out=[&](unsigned k,Vec v){a[k]=v.x;a[k+1]=v.y;a[k+2]=v.z;};
    out(0,m.right);out(4,m.up);out(8,m.at);out(12,m.pos);
}
struct Samples {
    const portable::SupportIndex& index;
    bool follow{};
    unsigned visual{},floor{},miss{};
    static bool sample(void* raw,Vec point,float& height,Vec& n)noexcept{
        auto& self=*static_cast<Samples*>(raw);
        if(self.visual+self.floor+self.miss>=2048 || !point.valid())return false;
        bool visible=false;portable::Point3 normal{};
        if(!self.index.probe({point.x,point.y,point.z},self.follow,height,normal,visible)){
            ++self.miss;return false;
        }
        ++(visible?self.visual:self.floor);
        n={normal[0],normal[1],normal[2]};return true;
    }
    Ground get(){return {this,nullptr,&sample};}
};
struct Track {
    std::shared_ptr<const portable::ActorDffSource> source;
    const Setup* setup{};
    Rig rig;
    Motion solver;
    Stairs sensor;
    std::array<Matrix,capacity> output;
    std::uint64_t stamp{},ticks{};
    int clip{};
    bool stepping{},sampled{},accepted{};
    Vec previous{};
};
bool same(std::string_view a,std::string_view b){
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](unsigned char l,unsigned char r){
        return std::tolower(l)==std::tolower(r);
    });
}
}
struct Session::State final:Channel {
    std::ostream& log;
    std::optional<Plan> plan;
    std::array<std::unique_ptr<Track>,4> tracks;
    portable::SupportIndex index;
    Host* host{};
    const portable::ArenaResources* scene{};
    unsigned context{};
    float elapsed{};
    std::uint64_t revision=~std::uint64_t{},stamp{};
    explicit State(std::ostream& out):log(out){}
    ~State(){reset();}
    void reset(){
        if(active==this)active=nullptr;
        tracks={};index={};scene=nullptr;host=nullptr;
    }
    void reload(){
        reset();plan.reset();revision=contentRevision;
        auto src=GetContent(key);
        if(!src)return;
        const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
        const auto& lock=status.at("lock");
        require(status.at("generation")==src->generation && lock.at("resources").at(key)==src->package);
        plan.emplace(parse(Json::parse(src->text),lock.at("settings").at(src->package)));
        log<<"locomotion mounted owner="<<src->package<<" generation="<<src->generation
           <<" models="<<plan->models.size()<<" blend="<<plan->options.blendTime<<" turn="<<plan->options.turnTime
           <<" body="<<plan->options.body<<" ik="<<plan->options.ik<<" stair="<<plan->stairs<<std::endl;
    }
    bool ready()const{
        return host && plan && revision==contentRevision && host->arena.get()==scene &&
               host->context_generation==context && freeScene(*host);
    }
    Track* get(std::uint32_t i,int& clip){
        auto& ptr=tracks.at(i);
        const auto& player=host->players.Slots().at(i);
        if(!player.actor || !player.actor->dff_source){ptr.reset();return nullptr;}
        const auto* playback=host->player_actions?host->player_actions->Playback(i):nullptr;
        const auto model=playback?std::string(playback->ModelName()):std::string(player.role.Text("RA_MODEL"));
        const auto action=playback?playback->Action():std::string_view(player.animation);
        const Setup* setup=plan->find(model);
        clip=0;
        for(unsigned k=0;k<plan->clips.size();k++)if(same(plan->clips[k],action))clip=int(k)+1;
        if(!setup || !clip){ptr.reset();return nullptr;}
        if(!ptr || ptr->source!=player.actor->dff_source || ptr->setup!=setup){
            ptr=std::make_unique<Track>();ptr->source=player.actor->dff_source;ptr->setup=setup;
            try{
                ptr->rig=bindRig(*plan,*setup,*ptr->source);
                log<<"locomotion bound slot="<<i<<" model="<<model<<" joints="<<ptr->rig.count
                   <<" links="<<ptr->rig.links.size()<<std::endl;
            }catch(const std::exception& e){
                log<<"locomotion rig rejected model="<<model<<" reason="<<e.what()<<std::endl;
            }
        }
        return ptr->rig.count?ptr.get():nullptr;
    }
    float maximum(const portable::PlayerRoster& players,std::uint32_t i,float dt)noexcept override{
        try{
            if(!ready() || &players!=&host->players || !plan->stairs || !(dt>0) || i!=players.Leader())return 0;
            int clip;auto* t=get(i,clip);if(!t || !t->accepted)return 0;
            const auto& p=players.Slots().at(i);
            auto root=unpack(portable::InstanceMatrix(p.position,p.rotation));
            auto direction=root.at;const auto step=root.pos-t->previous;
            if(!t->sampled || step.length2()>24.f*24.f)t->sensor.reset();
            else if(step.x*step.x+step.z*step.z>.01f)direction={step.x,0,step.z};
            t->previous=root.pos;t->sampled=true;
            Samples samples{index,true};
            const bool forced=t->sensor.update(root.pos,direction,samples.get());
            const float cap=forced?std::min(plan->pace,plan->distance/dt):0.f;
            if(plan->trace && forced!=t->stepping)
                log<<"locomotion stairs walk="<<forced<<" slot="<<i<<" cap="<<cap<<" dt="<<dt
                   <<" choice="<<host->controller.State().input.mode<<" visual="<<samples.visual<<" floor="<<samples.floor<<std::endl;
            t->stepping=forced;return cap;
        }catch(...){return 0;}
    }
    bool decorate(std::uint32_t i,const portable::Actor& actor,const portable::Matrix& modelRoot,std::span<portable::Matrix> frames)noexcept override{
        try{
            if(!ready() || i>=tracks.size() || actor.borrowed_skin_bind_frames || !actor.dff_source)return false;
            const auto& player=host->players.Slots().at(i);
            if(!player.actor || actor.dff_source!=player.actor->dff_source)return false;
            int clip;auto* t=get(i,clip);
            if(!t)return false;
            const auto& slots=t->source->hierarchy;
            for(auto frame:slots)if(frame>=frames.size())return false;
            if(t->stamp!=stamp){
                if(t->stamp+1!=stamp)t->solver.reset();
                t->stamp=stamp;t->accepted=false;
                for(std::size_t k=0;k<slots.size();++k)t->output[k]=unpack(frames[slots[k]]);
                for(const auto& leg:t->rig.legs){
                    const auto& a=t->output;
                    const float len=(a[leg.thigh].pos-a[leg.calf].pos).length()+(a[leg.calf].pos-a[leg.foot].pos).length();
                    if(!(len>plan->minLeg && len<plan->maxLeg)){t->solver.reset();return false;}
                }
                const auto root=unpack(modelRoot);
                Samples samples{index,clip==2 || (clip==1 && (!t->ticks || t->solver.feet.onTreads()))};
                if(!t->solver.process(t->output.data(),t->rig,root,clip,elapsed,plan->options,samples.get()))return false;
                t->accepted=true;++t->ticks;
                const auto& f=t->solver.feet;
                if(t->ticks==1 || (plan->trace && (t->ticks%12==0 || clip!=t->clip || t->solver.pivoting())))
                    log<<"locomotion pose slot="<<i<<" tick="<<t->ticks<<" clip="<<clip<<" dt="<<elapsed
                       <<" blend="<<t->solver.blend<<" speed="<<t->solver.speed<<" turn="<<t->solver.turnRate
                       <<" pivot="<<t->solver.pivoting()<<" treads="<<f.onTreads()<<" visual="<<samples.visual
                       <<" floor="<<samples.floor<<" miss="<<samples.miss<<" lock="<<f.lock[0]<<','<<f.lock[1]
                       <<" tilt="<<f.tilt[0]<<','<<f.tilt[1]<<" pelvis="<<f.pelvisShift
                       <<" residual="<<f.residual[0]<<','<<f.residual[1]<<std::endl;
                t->clip=clip;
            }
            if(!t->accepted)return false;
            for(std::size_t k=0;k<slots.size();++k)write(frames[slots[k]],t->output[k]);
            return true;
        }catch(...){return false;}
    }
};
Session::Session(std::ostream& out):state(std::make_unique<State>(out)){}
Session::~Session()=default;
void Session::sync(portable::ChapterHost& h,bool running,float dt)noexcept{
    auto& s=*state;
    try{
        if(s.revision!=contentRevision)s.reload();
        if(!s.plan)return;
        if(!running || !freeScene(h)){
            if(active==&s)active=nullptr;
            if(s.host)s.tracks={};
            return;
        }
        if(s.host!=&h || h.context_generation!=s.context || s.scene!=h.arena.get()){
            s.reset();
            s.index=portable::SupportIndex::Build(h.arena->world,h.arena->collision);
            s.host=&h;s.context=h.context_generation;s.scene=h.arena.get();
        }
        s.elapsed=std::isfinite(dt)?dt:0.f;++s.stamp;active=&s;
    }catch(const std::exception& e){
        s.reset();s.plan.reset();s.log<<"locomotion rejected reason="<<e.what()<<std::endl;
    }
}
}
