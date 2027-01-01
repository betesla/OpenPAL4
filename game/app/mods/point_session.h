#pragma once
#include "app/mods/dev_provider.h"
#include "app/mods/p0_bridge.h"
#include "app/mods/actor_snapshot.h"
#include "core/session/game_session.h"
#include "core/base/gbk.h"
#include "core/mods/point_file.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_sequence_anim.h"
#include "core/effects/effect_thunder.h"
#include <ostream>
#include <optional>

namespace pal4::mods::points {
class Session {
    std::ostream& trace;
    std::optional<Plan> plan;
    Packet output;
    Json state;
    std::string owner;
    std::uint64_t revision=contentRevision,context{},ticks{};
    double elapsed{};
    bool previousCombat{},fault{},hadCast{},hadAnchor{};
    unsigned anchorLogs{},discoveryLogs{};
    void load(){
        current=nullptr;
        plan.reset();
        owner.clear();
        state=nullptr;
        elapsed=0;ticks=0;fault=false;hadCast=hadAnchor=false;anchorLogs=discoveryLogs=0;
        if(auto res=GetContent(key)){
            owner=res->package;
#if defined(__ANDROID__) && !defined(PAL4_ANDROID_MOD_RENDER)
            trace<<"points unavailable: Android build has no shader compiler"<<std::endl;
            return;
#endif
            plan=parse(res->text);
            output=plan->base;
            current=&output;
            trace<<"points mounted owner="<<owner<<" query="<<wantsQuery(current)
                 <<" dynamicTriangles="<<output.device.dynamicTriangles<<" director="<<plan->handler<<std::endl;
        }
    }
    static std::string label(std::string_view raw){
        if(raw.size()>128)return {};
        std::string s(raw);
        if(std::any_of(s.begin(),s.end(),[](unsigned char c){return c>126;})){
            try{(void)Json(s).dump();}
            catch(const Json::exception&){try{s=portable::DecodeGbk(s);}catch(...){return {};}}
        }
        if(s.size()>128)return {};
        return s;
    }
    static const char* visual(const portable::EffectSequence& seq,std::size_t i){
        if(auto* p=seq.Particle(i))return p->Visible()?"particle":nullptr;
        if(auto* p=seq.Billboard(i))return p->Visible()?"billboard":nullptr;
        if(auto* p=seq.SequenceAnim(i))return p->Visible()?"sequence":nullptr;
        if(auto* p=seq.Clump(i))return p->Visible()?"clump":nullptr;
        if(auto* p=seq.Cylinder(i))return p->Visible()?"cylinder":nullptr;
        if(auto* p=seq.DynamicStrip(i))return p->Visible()?"dynamicStrip":nullptr;
        if(auto* p=seq.Strip(i))return p->Visible()?"strip":nullptr;
        if(auto* p=seq.Thunder(i))return p->Visible()?"thunder":nullptr;
        return nullptr;
    }
    static void collect(Sources& src,const portable::EffectDialog& dialog,const Event& event,
                        const Plan& cfg,unsigned depth=0){
        if(!dialog.Prepared()||dialog.Waiting())return;
        const auto& seq=dialog.Sequence();
        const auto time=seq.TaskSeconds();
        if(!(time>=0 && std::isfinite(time)))return;
        for(std::size_t i=0;i<seq.ObjectCount();++i){
            if(src.probes>=128 || src.anchors.size()>=16){src.limited=true;return;}
            ++src.probes;
            if(!dialog.Queued(i)||!seq.HasObject(i))continue;
            if(const auto* branch=seq.Nested(i)){
                if(depth>=3){src.limited=true;continue;}
                if(auto* child=branch->Child())collect(src,*child,event,cfg,depth+1);
                continue;
            }
            const char* kind=visual(seq,i);
            if(!kind)continue;
            const auto object=label(seq.ObjectName(i));
            if(!cfg.includeAnchors && std::none_of(cfg.rules.begin(),cfg.rules.end(),[&](const Rule& rule){
                return !rule.anchor.empty() && (rule.anchor=="visual"||rule.anchor==kind)
                       && (rule.object.empty()||rule.object==object)
                       && (rule.source=="effect"||(src.combat&&(rule.source!="cast"||event.cast)))
                       && (rule.name.empty()||rule.name==event.name);
            }))continue;
            // ObjectTransform already includes the actual task/parent transforms.
            // Sampling must not call Advance, PreRender or SnapshotView.
            const auto& m=seq.ObjectTransform(i);
            if(!std::all_of(m.begin(),m.end(),[](float x){return std::abs(x)<=1.e7f;}))continue;
            src.anchors.push_back({event.name,object,kind,dialog.RuntimeIdentity(),seq.TaskEpoch(),
                                   static_cast<unsigned>(i),event.cast,time,m,event.position});
        }
    }
    static Sources read(portable::ChapterHost& h,const Plan& cfg,bool roster){
        Sources src;
        src.combat=fight!=nullptr;
        if(!src.combat && h.players.Prepared()){
            const auto i=h.controller.State().actor;
            const auto& slots=h.players.Slots();
            if(i && *i<slots.size() && slots[*i].active){
                src.leader=slots[*i].position;
                src.hasLeader=true;
            }
        }
        if(src.combat&&roster){
            const auto snapshot=actors::snapshot(h);
            for(const auto& actor:snapshot.at("actors"))
                if(actor.at("kind")=="battle"&&actor.at("visible")&&src.roster.size()<32)
                    src.roster.push_back({vec(actor.at("position")),actor.at("role").get<std::string>(),false});
        }
        auto* fx=src.combat?fight:h.effect_playback.get();
        if(cfg.effects&&fx){
            std::vector<const portable::EffectDialog*> retained;
            fx->Visit([&](unsigned,const portable::EffectDialog& dialog){
                auto id=dialog.RuntimeId();
                if(!id||!dialog.Prepared()||dialog.Waiting())return;
                const portable::EffectPlayback::Handle handle{*id,fx->GroupToken()};
                if(fx->Dialog(handle)!=&dialog)return;
                const bool cast=src.combat&&fx->AttachedCast(handle)!=0;
                if(src.effects.size()==32){
                    if(cfg.anchors)src.limited=true;
                    if(!cast||src.effects.back().cast)return;
                    src.effects.pop_back();
                    if(cfg.anchors)retained.pop_back();
                }
                const auto& m=dialog.WorldTransform();
                auto name=std::string(fx->Name(handle));
                if(std::any_of(name.begin(),name.end(),[](unsigned char c){return c>126;})){
                    try{(void)Json(name).dump();}
                    catch(const Json::exception&){try{name=portable::DecodeGbk(name);}catch(...){name.clear();}}
                }
                Event e{{m[12],m[13],m[14]},std::move(name),cast};
                if(cast)src.effects.insert(src.effects.begin(),std::move(e));
                else src.effects.push_back(std::move(e));
                if(cfg.anchors){
                    if(cast)retained.insert(retained.begin(),&dialog);
                    else retained.push_back(&dialog);
                }
            });
            for(std::size_t i=0;i<retained.size();++i){
                const auto& e=src.effects[i];
                if(!cfg.includeAnchors && std::none_of(cfg.rules.begin(),cfg.rules.end(),[&](const Rule& r){
                    return !r.anchor.empty() && (r.source=="effect"||(src.combat&&(r.source!="cast"||e.cast)))
                           && (r.name.empty()||r.name==e.name);
                }))continue;
                collect(src,*retained[i],e,cfg);
            }
        }
        return src;
    }
    Packet direct(Packet packet,const Sources& src,float dt){
        Json effects=Json::array(),actors=Json::array();
        for(const auto& e:src.effects)effects.push_back({{"name",e.name},{"position",e.position},{"cast",e.cast}});
        for(const auto& a:src.roster)actors.push_back({{"role",a.name},{"position",a.position}});
        Json snap={{"format",1},{"seconds",elapsed},{"dt",dt},{"state",state},
            {"combat",src.combat},{"leader",src.hasLeader?Json(src.leader):Json(nullptr)},
            {"effects",effects},{"actors",actors},{"remaining",4-packet.count},{"rayBudget",8-packet.rays}};
        if(plan->includeAnchors){
            auto& list=snap["anchors"]=Json::array();
            for(const auto& a:src.anchors)list.push_back(a.describe());
            snap["anchorsLimited"]=src.limited;
        }
        auto reply=Json::parse(DevRequest(Json{{"op","service.json"},{"api",api},{"owner",owner},
            {"version","^1.0.0"},{"handler",plan->handler},{"value",snap}}.dump()));
        need(!reply.contains("error")&&reply.at("provider")==owner);
        const auto& result=reply.at("result");
        auto accepted=merge(packet,result);
        state=result.value("state",Json(nullptr));
        return accepted;
    }
public:
    explicit Session(std::ostream& log):trace(log){load();}
    Session(const Session&)=delete;
    ~Session(){if(current==&output)current=nullptr;}
    void sync(portable::ChapterHost& h,bool running,float dt){
        try{
            if(revision!=contentRevision){revision=contentRevision;load();}
            if(!plan)return;
            output=plan->base;
            const bool combat=fight!=nullptr;
            if(!running||context!=h.context_generation||combat!=previousCombat){
                context=h.context_generation;previousCombat=combat;
                state=nullptr;elapsed=0;ticks=0;fault=false;
                hadCast=hadAnchor=false;anchorLogs=discoveryLogs=0;
            }
            if(!running||(!combat&&!h.arena))return;
            if(!std::isfinite(dt)||dt<0)dt=0;
            const auto& cfg=*plan;
            const bool roster=!cfg.handler.empty()||std::any_of(cfg.rules.begin(),cfg.rules.end(),
                [](const Rule& r){return r.source=="battle";});
            const auto src=read(h,cfg,roster);
            Matches audit;
            output=sample(cfg,src,cfg.anchors&&output.device.audit?&audit:nullptr);
            bool activeAnchor=false;
            if(cfg.anchors&&output.device.audit){
                // Candidate telemetry is explicitly distinct from selected/charged lights.
                // Report only on audit builds of the document, and cap per scene.
                if(discoveryLogs<512 && ticks%4==0){
                    for(const auto& a:src.anchors){
                        if(discoveryLogs>=512)break;
                        auto candidate=a.describe();
                        candidate["tick"]=ticks+1;candidate["combat"]=combat;candidate["limited"]=src.limited;
                        trace<<"points candidate "<<candidate.dump(-1,' ',false,Json::error_handler_t::replace)<<'\n';
                        ++discoveryLogs;
                    }
                }
                for(unsigned i=0;i<output.count;++i)if(audit.anchor[i]>=0){
                    activeAnchor=true;
                    if(anchorLogs>=1024 || (hadAnchor && ticks%3!=0))continue;
                    const auto& a=src.anchors.at(static_cast<unsigned>(audit.anchor[i]));
                    auto row=a.describe();
                    row["tick"]=ticks+1;row["combat"]=combat;row["limited"]=src.limited;
                    row["rule"]=audit.rule[i];row["lamp"]=output.lights[i].position;
                    row["power"]=output.lights[i].power;
                    trace<<"points anchor "<<row.dump(-1,' ',false,Json::error_handler_t::replace)<<std::endl;
                    ++anchorLogs;
                }
                if(hadAnchor&&!activeAnchor&&anchorLogs<1024){
                    trace<<"points anchors stopped tick="<<ticks+1<<" probes="<<src.probes<<std::endl;
                    ++anchorLogs;
                }
            }
            elapsed+=dt;
            if(!fault&&!cfg.handler.empty())output=direct(output,src,dt);
            const bool cast=!src.effects.empty()&&src.effects.front().cast;
            if(output.device.audit && (++ticks<=3 || ticks%120==0 || (cast&&(!hadCast||ticks%12==0))
                || activeAnchor!=hadAnchor || (activeAnchor&&ticks%12==0))){
                trace<<"points source combat="<<combat<<" leader="<<src.hasLeader<<" effects="<<src.effects.size()
                     <<" cast="<<cast
                     <<" count="<<output.count<<" rays="<<output.rays;
                for(unsigned i=0;i<output.count;++i){
                    const auto& l=output.lights[i];
                    trace<<" pos="<<l.position[0]<<','<<l.position[1]<<','<<l.position[2]<<" power="<<l.power;
                }
                trace<<std::endl;
            }
            hadCast=cast;hadAnchor=activeAnchor;
        }catch(const std::exception& e){
            if(!fault)trace<<"points rejected: "<<e.what()<<std::endl;
            fault=true;
        }
    }
};
}
