#include "core/mods/point_file.h"
#include <iostream>
using namespace pal4::mods::points;
void check(bool ok){if(!ok)throw std::runtime_error("point policy assertion");}
template<class F> void reject(F f){try{f();}catch(const std::exception&){return;}check(false);}
int main(){
    auto plan=parse(R"({"format":1,"mode":"query","dynamicTriangles":16384,"lights":[
        {"source":"leader","color":[1,1,1],"position":[1,2,3],"emitter":3,"samples":4},
        {"source":"cast","color":[1,0,0],"position":[0,7,0],"emitter":1,"samples":3},
        {"source":"effect","name":"fire","radius":24,"color":[0,0,1]}]})");
    check(!current&&!live()&&wantsQuery(&plan.base)&&plan.effects);
    Sources s;
    check(sample(plan,s).count==0);
    s.hasLeader=true;s.leader={10,20,30};
    auto p=sample(plan,s);
    check(p.count==1 && p.rays==4 && p.lights[0].position==Vec{11,22,33});
    s.leader={-1,-2,-3};
    check(sample(plan,s).lights[0].position==Vec{0,0,0});
    s.combat=true;
    s.effects={{{4,2,1},"fire",false},{{0,2,5},"boom",true}};
    p=sample(plan,s);
    check(p.count==2&&p.rays==4&&p.lights[0].position==Vec{0,9,5}&&p.lights[1].radius==24);
    auto add=Json::parse(R"({"lights":[{"color":[1,2,0],"position":[1,2,3],"radius":100,"power":4,"samples":4,"emitter":9}]})");
    auto result=merge(p,add);
    check(result.rays==8 && result.count==3 && p.count==2);
    reject([&]{merge(result,add);});
    for(auto field:{"power","radius","samples","shadow","emitter","unknown"}){
        auto bad=add;bad["lights"][0][field]=-1;
        reject([&]{merge(p,bad);});
    }
    auto bad=add;bad["lights"][0]["source"]="cast";reject([&]{merge(p,bad);});
    bad=add;bad["state"]=std::string(4096,'x');reject([&]{merge(p,bad);});
    s.effects.clear();check(!sample(plan,s).count);
    s.combat=false;s.hasLeader=false;check(!sample(plan,s).count);
    auto raster=parse(R"({"format":1,"mode":"raster","handler":"lights"})");
    check(!wantsQuery(&raster.base));
    reject([]{parse(R"({"format":1,"mode":"query","handler":"lights","dynamicTriangles":65537})");});
    const auto fx=Json::parse(R"({"format":1,"mode":"raster","lights":[
        {"source":"cast","name":"burst","anchor":"particle","object":"spout","local":true,
         "position":[2,0,1],"color":[1,0.5,0.25],"power":4,"envelope":[[0.1,0],[0.3,1],[0.5,0]]},
        {"source":"battleEffect","anchor":"visual","ordinal":1,"position":[2,0,1],"color":[1,1,1]}]})");
    auto bound=parse(fx.dump());
    check(bound.effects && bound.anchors && !bound.includeAnchors && !plan.anchors);
    Sources frame;
    frame.combat=true;
    frame.effects.push_back({{999,999,999},"burst",true});
    check(sample(bound,frame).count==0); // never substitute a root or a stale child
    Anchor emitter{"burst","spout","particle",34,2,5,true,.2f,
                   {0,2,0,0, -1,0,0,0, 0,0,1,0, 7,8,9,1},{}};
    frame.anchors={emitter};
    frame.anchors.front().cast=false;
    check(sample(bound,frame).count==0);
    frame.anchors.push_back(emitter);
    Matches audit;
    auto batch=sample(bound,frame,&audit);
    check(batch.count==2 && audit.anchor[0]==1 && audit.rule[0]==0);
    check(batch.lights[0].position==Vec{7,12,10} && std::abs(batch.lights[0].power-2)<.001f);
    check(batch.lights[1].position==Vec{9,8,10});
    frame.anchors[1].matrix[12]=101;
    check(sample(bound,frame).lights[0].position[0]==101);
    frame.anchors[1].seconds=.6f;
    check(sample(bound,frame).count==1);
    frame.anchors[1].seconds=0;
    check(sample(bound,frame).count==1);
    frame.anchors[1].seconds=.3f;
    check(sample(bound,frame).lights[0].power==4);
    frame.anchors[1].object="other";
    check(sample(bound,frame).count==1);
    frame.combat=false;
    check(sample(bound,frame).count==0);
    check(emitter.describe().at("dialog")=="34");
    auto scripted=parse(R"({"format":1,"mode":"query","handler":"sync","includeAnchors":true})");
    check(scripted.anchors && scripted.includeAnchors);
    for(const char* v:{"[]","[[0,1],[0,1]]","[[-1,0],[1,1]]","[[0,1],[1,2]]"}){
        auto x=fx;x["lights"][0]["envelope"]=Json::parse(v);
        reject([&]{parse(x.dump());});
    }
    auto x=fx;x["lights"][0]["anchor"]="pointer";
    reject([&]{parse(x.dump());});
    x=fx;x["lights"][0]["ordinal"]=16;
    reject([&]{parse(x.dump());});
    x=fx;x["lights"][0]["source"]="leader";
    reject([&]{parse(x.dump());});
    x=fx;x["lights"][0].erase("anchor");
    reject([&]{parse(x.dump());});
    bad=add;bad["lights"][0]["anchor"]="particle";
    reject([&]{merge(p,bad);});
    std::cout<<"PASS point source lifetime, VM packet and shadow budget\n";
}
