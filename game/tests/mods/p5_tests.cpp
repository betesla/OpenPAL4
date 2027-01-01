#include "core/mods/ui_system.h"
#include "core/mods/media_track.h"
#include "core/mods/display_contract.h"
#include "core/mods/content_registry.h"
#include "core/mods/story_nodes.h"
#include "story_p8_tests.h"
#include "core/mods/view_spec.h"
#include "core/session/display_report.h"
#include <cmath>
#include <iostream>

void test_media_gain();
using namespace pal4;
using Json=nlohmann::json;
static void check(bool ok){if(!ok)throw std::runtime_error("unexpected P5 result");}
static void rejects(auto operation){
    try{operation();}catch(const std::exception&){return;}
    throw std::runtime_error("accepted invalid P5 request");
}
static void panel(){
    mods::ui::System ui;
    auto doc=Json::parse(R"({"format":1,"id":"panel","safeInset":28,"controls":[{"type":"button","anchor":"br","id":"go","text":"Go","action":"run","x":10,"y":20,"width":100,"height":40}]})");
    const auto load=[&]{ui.Load({{"ui/main",{"demo.sample",doc.dump()}}});};
    load();ui.SetVisible(true);
    const auto& c=ui.Panels().at(0).controls.at(0);
    check(c.x==662 && c.y==512);
    int calls{};
    auto action=[&](auto,auto,auto){++calls;};
    for(auto [w,h]:{std::pair{800.f,600.f},{1920.f,1080.f},{2440.f,1080.f}}){
        float k=std::min(w/800,h/600),left=(w-800*k)/2,top=(h-600*k)/2;
        const auto point=[&](float x,float y){
            const float tx=(left+x*k)/w,ty=(top+y*k)/h;
            return ui.Pointer((tx*w-left)/k,(ty*h-top)/k,true,false,action) &&
                   ui.Pointer((tx*w-left)/k,(ty*h-top)/k,false,true,action);
        };
        check(point(c.x+1,c.y+1) && !point(c.x-1,c.y+1));
        const auto movie=portable::VideoBounds(w,h,800,600,true,true);
        check(movie.x==0 && movie.width==w && movie.y<=0 && std::abs(2*movie.y+movie.height-h)<.01f);
        const auto fit=portable::VideoBounds(w,h,800,600,true,false);
        check(std::abs(fit.x-left)<.01f && std::abs(fit.y-top)<.01f);
    }
    check(calls==3);
    doc["controls"][0]["anchor"]="bad";rejects(load);
    doc["controls"][0]["anchor"]="tl";doc["safeInset"]=201;rejects(load);
    check(ui.Panels().at(0).controls.at(0).x==662);
    const auto policy=mods::DisplayPolicy::Parse({{"format",1},{"samples",8},{"video","fill_width_crop"}});
    check(policy.crop && !policy.required && policy.samples==8);
    rejects([]{mods::DisplayPolicy::Parse({{"format",1},{"samples",3}});});
    rejects([]{mods::DisplayPolicy::Parse({{"format",1},{"required",true}});});
    portable::DisplayReport r{8,7,4};
    check(std::string_view(r.reason())=="unsupported");
    r.mask=15;check(std::string_view(r.reason())=="allocation");
    r.active=8;check(std::string_view(r.reason())=="none");
}
static void scopes(){
    const auto track=mods::MediaTrack::Parse(R"({"schema":1,"markers":[{"at":110,"name":"begin"}],"subtitles":[{"start":20,"end":45,"text":"msg"}]})",{},120);
    check(track.marker(119) && !track.marker(100) && track.subtitle(20) && !track.subtitle(45));
    rejects([]{mods::MediaTrack::Parse(R"({"schema":1,"schema":1})",{},120);});
    rejects([]{mods::MediaTrack::Parse(R"({"schema":1,"expressions":[{"actor":"bad","clip":"clip","start":0,"end":50}]})",{},120);});
    auto doc=Json::parse(R"({"format":1,"rooms":{"a":{"world":"A","room":"B","spawn":[1,2,3]}},"enemies":{"a":{"id":101,"base":1,"skills":[{"table":"Skill","id":100,"base":42}]}}})");
    story::Registry r;r.add("one",doc);r.add("two",doc);
    check(r.rooms.size()==2 && r.enemies.size()==2);
    rejects([&]{r.add("one",doc);});
    doc["enemies"]["a"]["skills"][0]["table"]="Other";
    rejects([&]{story::Registry{}.add("three",doc);});
    doc["rooms"]["a"]["spawn"]={1,2};doc.erase("enemies");
    rejects([&]{story::Registry{}.add("three",doc);});
    rejects([]{mods::ReadView("view/modal",R"({"schema":1})");});
    auto pred=story::Predicate({{"global",0},{"cmp","ge"},{"value",10}});
    check(pred.matches(std::array{11},[](int){return 0;}));
    rejects([]{story::Predicate({{"global",48},{"cmp","ge"},{"value",10}});});
}
int main(){
    try{
        test_media_gain();panel();scopes();test_story_p8();
        std::cout<<"PASS P8 encounter copy, receipt, checkpoint, wait and anchor policies\n";
        std::cout<<"PASS media, viewport, anchors, touch edges, fallback, scopes, predicates\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
