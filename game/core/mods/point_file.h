#pragma once
#include "render/point_light.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>
#include <cstdint>

namespace pal4::mods::points {
using Json=nlohmann::json;
using namespace pal4::portable::points;
inline constexpr auto key="render/light/points", contract="vk.render.points@1", api="render.points";
inline void need(bool ok){if(!ok)throw std::invalid_argument("invalid point light document or budget");}
inline void fields(const Json& j,std::initializer_list<std::string_view> allowed){
    need(j.is_object());
    for(const auto& [k,_]:j.items())need(std::find(allowed.begin(),allowed.end(),k)!=allowed.end());
}
inline Vec vec(const Json& j){
    need(j.is_array()&&j.size()==3);
    for(const auto& v:j)need(v.is_number()&&std::abs(v.get<double>())<=1.e7);
    return j.get<Vec>();
}
inline unsigned integer(const Json& j,unsigned limit){
    need(j.is_number_integer()&&j>=0&&j<=limit);
    return j.get<unsigned>();
}
struct Rule {
    Lamp lamp;
    std::string source,name,anchor,object;
    unsigned ordinal{};
    bool local{};
    std::vector<std::pair<float,float>> envelope;
    float intensity(float time)const noexcept{
        if(envelope.empty())return 1;
        if(!std::isfinite(time) || time<envelope.front().first || time>envelope.back().first)return 0;
        for(std::size_t i=1;i<envelope.size();++i){
            const auto [t0,p0]=envelope[i-1];
            const auto [t1,p1]=envelope[i];
            if(time<=t1)return std::clamp(p0+(p1-p0)*((time-t0)/(t1-t0)),0.f,1.f);
        }
        return 0;
    }
};
struct Plan {
    Packet base;
    std::vector<Rule> rules;
    std::string handler;
    bool effects{},anchors{},includeAnchors{};
};
inline Rule readRule(const Json& r,bool dynamic){
    fields(r,{"position","color","power","radius","emitter","shadow","samples","source","name",
              "anchor","object","ordinal","local","envelope"});
    Rule v;
    v.source=r.value("source","world");
    v.name=r.value("name","");
    const bool effect=v.source=="cast"||v.source=="effect"||v.source=="battleEffect";
    need(v.source=="world"||(!dynamic&&(effect||v.source=="leader"||v.source=="battle")));
    need(v.name.empty()||(!dynamic&&v.name.size()<=128&&(effect||v.source=="battle")));
    if(r.contains("anchor")){
        need(effect&&!dynamic);
        v.anchor=r.at("anchor").get<std::string>();
        need(v.anchor=="visual"||v.anchor=="particle"||v.anchor=="billboard"||v.anchor=="clump"||
             v.anchor=="sequence"||v.anchor=="cylinder"||v.anchor=="strip"||v.anchor=="dynamicStrip"||
             v.anchor=="thunder");
        v.object=r.value("object","");
        need(v.object.size()<=128);
        if(r.contains("ordinal"))v.ordinal=integer(r.at("ordinal"),15);
        if(r.contains("local")){need(r.at("local").is_boolean());v.local=r.at("local").get<bool>();}
        if(r.contains("envelope")){
            const auto& curve=r.at("envelope");
            need(curve.is_array()&&curve.size()>=2&&curve.size()<=16);
            for(const auto& knot:curve){
                need(knot.is_array()&&knot.size()==2&&knot[0].is_number()&&knot[1].is_number());
                float t=knot[0].get<float>(),power=knot[1].get<float>();
                need(t>=0 && t<=3600 && power>=0 && power<=1 &&
                     (v.envelope.empty()||t>v.envelope.back().first));
                v.envelope.emplace_back(t,power);
            }
        }
    }else need(!r.contains("object")&&!r.contains("ordinal")&&!r.contains("local")&&!r.contains("envelope"));
    auto& l=v.lamp;
    if(v.source=="world"||r.contains("position"))l.position=vec(r.at("position"));
    l.color=vec(r.at("color"));
    const std::pair<const char*,float*> values[]={{"radius",&l.radius},{"power",&l.power},{"emitter",&l.emitter},{"shadow",&l.shadow}};
    for(auto [k,p]:values)
        if(r.contains(k)){need(r.at(k).is_number());*p=r.at(k).get<float>();}
    if(r.contains("samples"))l.samples=integer(r.at("samples"),4);
    need(l.valid());
    return v;
}
inline Plan parse(std::string_view text){
    need(!text.empty()&&text.size()<=16384);
    const auto j=Json::parse(text);
    fields(j,{"format","mode","bias","audit","dynamicTriangles","lights","handler","includeAnchors"});
    need(integer(j.at("format"),1)==1);
    Plan plan;
    auto& device=plan.base.device;
    const auto mode=j.at("mode").get<std::string>();
    need(mode=="query"||mode=="raster");
    device.mode=mode=="query"?portable::DirectionalLight::Mode::query:portable::DirectionalLight::Mode::raster;
    device.audit=j.value("audit",false);
    if(j.contains("bias")){need(j.at("bias").is_number());device.bias=j.at("bias").get<float>();}
    if(j.contains("dynamicTriangles"))device.dynamicTriangles=integer(j.at("dynamicTriangles"),65536);
    need(device.valid());
    plan.handler=j.value("handler","");
    need(plan.handler.size()<=64);
    plan.effects=!plan.handler.empty();
    if(j.contains("includeAnchors")){
        need(j.at("includeAnchors").is_boolean() && !plan.handler.empty());
        plan.anchors=plan.includeAnchors=j.at("includeAnchors").get<bool>();
    }
    if(j.contains("lights")){
        const auto& lights=j.at("lights");
        need(lights.is_array()&&lights.size()<=4);
        Packet probe;
        for(const auto& r:lights){
            auto rule=readRule(r,false);
            need(probe.append(rule.lamp));
            if(rule.source=="cast"||rule.source=="battleEffect"||rule.source=="effect")plan.effects=true;
            if(!rule.anchor.empty())plan.anchors=true;
            plan.rules.push_back(std::move(rule));
        }
    }
    need(!plan.handler.empty()||!plan.rules.empty());
    return plan;
}
struct Event {Vec position;std::string name;bool cast{};};
struct Anchor {
    std::string name,object,kind;
    std::uint64_t dialog{};
    unsigned epoch{},slot{};
    bool cast{};
    float seconds{};
    std::array<float,16> matrix{};
    Vec root{};
    Vec origin()const noexcept{return {matrix[12],matrix[13],matrix[14]};}
    Vec place(Vec offset,bool local)const noexcept{
        Vec p=origin();
        for(unsigned axis=0;axis<3;++axis){
            if(local)for(unsigned i=0;i<3;++i)p[axis]+=matrix[axis+4*i]*offset[i];
            else p[axis]+=offset[axis];
        }
        return p;
    }
    Json describe()const{
        return {{"name",name},{"object",object},{"kind",kind},{"cast",cast},{"position",origin()},{"root",root},
                {"seconds",seconds},{"slot",slot},{"epoch",epoch},{"dialog",std::to_string(dialog)}};
    }
};
struct Sources {
    bool combat{},hasLeader{};
    Vec leader{};
    std::vector<Event> effects,roster;
    std::vector<Anchor> anchors;
    unsigned probes{};
    bool limited{};
};
struct Matches {
    // This frame only. No reference to a live Dialog, object or native pointer escapes read().
    std::array<int,4> anchor{-1,-1,-1,-1};
    std::array<unsigned,4> rule{};
};
inline Packet sample(const Plan& plan,const Sources& src,Matches* audit=nullptr){
    auto packet=plan.base;
    for(std::size_t i=0;i<plan.rules.size();++i){
        const auto& r=plan.rules[i];
        if(!r.anchor.empty()){
            if(r.source!="effect"&&!src.combat)continue;
            auto skip=r.ordinal;
            for(std::size_t j=0;j<src.anchors.size();++j){
                const auto& a=src.anchors[j];
                if((r.source=="cast"&&!a.cast) || (r.anchor!="visual"&&r.anchor!=a.kind) ||
                   (!r.name.empty()&&r.name!=a.name) || (!r.object.empty()&&r.object!=a.object))continue;
                if(skip){--skip;continue;}
                Lamp l=r.lamp;
                l.position=a.place(l.position,r.local);
                l.power*=r.intensity(a.seconds);
                if(l.power>0 && l.valid()){
                    const auto index=packet.count;
                    need(packet.append(l));
                    if(audit){
                        audit->anchor.at(index)=static_cast<int>(j);
                        audit->rule.at(index)=static_cast<unsigned>(i);
                    }
                }
                break;
            }
            continue;
        }
        const Vec* origin{};
        if(r.source=="leader"){
            if(!src.hasLeader||src.combat)continue;
            origin=&src.leader;
        }else if(r.source!="world"){
            if(r.source!="effect"&&!src.combat)continue;
            const auto& events=r.source=="battle"?src.roster:src.effects;
            for(const auto& event:events){
                if(r.source=="cast"&&!event.cast)continue;
                if(!r.name.empty()&&r.name!=event.name)continue;
                origin=&event.position;
                break;
            }
            if(!origin)continue;
        }
        auto value=r.lamp;
        if(origin)for(int i=0;i<3;++i)value.position[i]+=(*origin)[i];
        need(packet.append(value));
    }
    return packet;
}
inline Packet merge(Packet packet,const Json& result){
    fields(result,{"lights","state"});
    const auto& lights=result.at("lights");
    need(lights.is_array()&&lights.size()<=4-packet.count);
    for(const auto& r:lights)need(packet.append(readRule(r,true).lamp));
    if(result.contains("state"))need(result.at("state").dump().size()<=4096);
    return packet;
}
}
