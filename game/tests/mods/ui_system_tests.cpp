#include "core/mods/ui_system.h"
#include <cstdlib>
#include <iostream>
#define REQUIRE(x) do { if(!(x)){std::cerr<<"failed: " #x << " line " << __LINE__ << "\n";return EXIT_FAILURE;} } while(false)
#include <stdexcept>
using namespace pal4::mods::ui;
int main(){
    System ui;const std::string declaration=R"({"format":1,"id":"panel","controls":[{"type":"button","id":"go","text":"Go","action":"run","bindings":["key:F6","pad:X"],"value":7,"x":10,"y":20,"width":100,"height":40}]})";
    ui.Load({{"ui/main",{"demo.sample",declaration}}});ui.SetVisible(true);
    int calls=0;auto action=[&](auto owner,auto handler,int value){if(owner!="demo.sample"||handler!="run"||value!=7)calls=-100;else ++calls;};
    REQUIRE(ui.Pointer(20,30,true,false,action));REQUIRE(ui.Pointer(20,30,false,true,action));REQUIRE(calls==1);
    REQUIRE(ui.Pointer(20,30,true,false,action));ui.SetVisible(false);ui.SetVisible(true);
    REQUIRE(!ui.Pointer(20,30,false,true,action));REQUIRE(calls==1);
    REQUIRE(ui.Shortcut("key:F6",true,false,action));REQUIRE(ui.Shortcut("key:F6",false,true,action));REQUIRE(calls==2);
    REQUIRE(ui.Activate(true,false,action));REQUIRE(ui.Activate(false,true,action));REQUIRE(calls==3);
    bool rejected=false;try{ui.Load({{"ui/a",{"demo.a",declaration}},{"ui/b",{"demo.b",declaration}}});}catch(const std::invalid_argument&){rejected=true;}
    REQUIRE(rejected && ui.Panels().size()==1);
    const std::string overlapping=R"({"format":1,"id":"other","controls":[{"type":"button","id":"b","text":"B","action":"run","x":20,"y":30,"width":100,"height":40}]})";
    rejected=false;try{ui.Load({{"ui/a",{"demo.a",declaration}},{"ui/b",{"demo.b",overlapping}}});}catch(const std::invalid_argument&){rejected=true;}
    REQUIRE(rejected && ui.Panels().size()==1);
    for(auto bad:{"2147483648","-2147483649","0.5","true"}){
        auto spec=declaration;
        spec.replace(spec.find("\"value\":7")+8,1,bad);
        rejected=false;
        try{ui.Load({{"ui/a",{"demo.a",spec}}});}catch(const std::invalid_argument&){rejected=true;}
        REQUIRE(rejected && ui.Panels().at(0).controls.at(0).value==7);
    }
    auto scene=declaration;scene.insert(1,R"("scene":"scene/main",)");
    ui.Load({{"ui/main",{"demo.sample",scene}}});
    scenePanels[{"demo.other","scene/main"}]={{"go","Elsewhere"}};
    REQUIRE(!ui.Pointer(20,30,true,false,action) && !ui.Navigate(1));
    REQUIRE(!ui.Shortcut("key:F6",true,false,action));
    scenePanels[{"demo.sample","scene/main"}]={{"go","Enter"}};
    REQUIRE(ui.Pointer(20,30,true,false,action));
    scenePanels.clear();
    REQUIRE(ui.Pointer(20,30,false,true,action) && calls==3);
    REQUIRE(ui.Escape() && !ui.Visible());
    // Opt-in meter follows a successful *returned* value, not the button delta.
    const std::string meter=R"json({"format":1,"id":"gain","osd":{"step":{
        "title":"Gain","unit":"%","maximum":300,"segments":3,"marker":")","empty":"x",
        "durationMs":1600,"fadeMs":350}},
        "controls":[{"type":"button","id":"more","text":"+","action":"step","value":5,
        "bindings":["press:]"],"x":100,"y":140,"width":100,"height":40}]})json";
    Feedback values;
    auto config=ui.LoadWithFeedback({{"ui/main",{"demo.a",meter}}});
    REQUIRE(config.size()==1);
    const auto& definition=config.begin()->second;
    REQUIRE(definition.Count(0)==0 && definition.Count(1)==1 && definition.Count(100)==1);
    REQUIRE(definition.Count(101)==2 && definition.Count(200)==2 && definition.Count(300)==3);
    values.Reset(config);
    REQUIRE(!values.At(0));
    values.Commit("demo.a","step",95,0);
    REQUIRE(values.At(0)->text=="Gain 95% )" && values.At(1250)->opacity==1.f);
    REQUIRE(values.At(1425)->opacity==.5f && !values.At(1600));
    values.Commit("demo.a","step",0,2000);
    REQUIRE(values.At(2100)->text=="Gain 0% x");
    values.Commit("demo.a","step",205,2200);
    values.Commit("demo.b","step",10,2200);
    values.Commit("demo.a","step",-1,2200);
    REQUIRE(values.At(2300)->text=="Gain 205% )))");
    values.Reset();REQUIRE(!values.At(2300));
    auto conflict=meter;
    conflict.replace(conflict.find("press:]"),7,"press:F6");
    rejected=false;
    try {ui.Load({{"ui/a",{"one",declaration}},{"ui/b",{"two",conflict}}});}
    catch(const std::invalid_argument& e){
        const std::string why=e.what();
        rejected=why.find("key:F6")!=why.npos && why.find("one/")!=why.npos && why.find("two/")!=why.npos;
    }
    REQUIRE(rejected && ui.Panels().front().id=="gain");
    for(const auto& [original,invalid]:std::map<std::string,std::string>{
        {"350","1601"},{"1600","0"},{"300","-1"},{"press:]","press:Escape"},{"\"segments\":3","\"segments\":1.5"}}){
        auto broken=meter;
        broken.replace(broken.find(original),original.size(),invalid);
        rejected=false;
        try {ui.Load({{"ui/main",{"demo.a",broken}}});}catch(const std::invalid_argument&){rejected=true;}
        REQUIRE(rejected && ui.Panels().front().id=="gain");
    }
    // Two independently signed panels: a narrow entry straddles a long row.
    // Labels/actions are synthetic; geometry matches the mobile manager repro.
    {
        const std::string small=R"({"format":1,"id":"entry","controls":[{"type":"button","id":"open","text":"Menu","action":"open","value":9,"x":10,"y":180,"width":90,"height":48}]})";
        std::string row=R"({"format":1,"id":"row","controls":[)";
        for(int i=0;i<6;++i){
            if(i)row+=",";
            row+=R"({"type":"button","id":"b)"+std::to_string(i)+R"(","action":"choose","text":"Opt","x":)"+
                 std::to_string(8+i*131)+R"(,"y":164,"width":126,"height":44,"value":)"+std::to_string(i)+"}";
        }
        row+="]}";
        System stack;stack.SetVisible(true);
        const std::map<std::string,std::pair<std::string,std::string>> sources{
            {"ui/panels/entry",{"one",small}},{"ui/panels/row",{"two",row}}};
        stack.Load(sources);
        const auto& entry=stack.Panels()[0].controls[0];
        REQUIRE(entry.x==10 && entry.y==212);
        std::vector<std::string> fired;
        auto send=[&](auto package,auto handler,int v){
            fired.push_back(std::string(package)+"/"+std::string(handler)+"/"+std::to_string(v));
        };
        for(int i=0;i<6;++i){
            const auto& c=stack.Panels()[1].controls[i];
            REQUIRE(c.x==8+131*i && c.y==164);
            REQUIRE(stack.Pointer(c.x+15,190,true,false,send));
            REQUIRE(stack.Pointer(c.x+15,190,false,true,send));
            REQUIRE(fired.back()=="two/choose/"+std::to_string(i));
        }
        REQUIRE(!stack.Pointer(20,209,true,false,send));
        REQUIRE(stack.Pointer(20,190,true,false,send) && stack.Pointer(20,222,false,true,send));
        REQUIRE(fired.size()==6);
        REQUIRE(stack.Pointer(20,222,true,false,send) && stack.Pointer(20,222,false,true,send));
        REQUIRE(fired.size()==7 && fired.back()=="one/open/9");
        REQUIRE(stack.Navigate(1) && stack.Focus()==1);
        REQUIRE(stack.Activate(true,false,send) && stack.Activate(false,true,send));
        REQUIRE(fired.size()==8 && fired.back()=="two/choose/0");
        REQUIRE(stack.Pointer(20,222,true,false,send));
        stack.Load({{"ui/panels/entry",{"one",small}}});
        REQUIRE(stack.Panels()[0].controls[0].y==180);
        REQUIRE(!stack.Pointer(20,222,false,true,send) && fired.size()==8);
        stack.Load(sources);
        REQUIRE(stack.Panels()[0].controls[0].y==212);
        auto blocked=[&](std::string owner,std::string a,std::string b){
            try{stack.Load({{"ui/panels/a",{"one",a}},{"ui/panels/b",{owner,b}}});}
            catch(const std::invalid_argument& e){
                const std::string why=e.what();
                return why.find("one/entry/open")!=why.npos && why.find(owner+"/row/b0")!=why.npos;
            }
            return false;
        };
        REQUIRE(blocked("one",small,row));
        auto fixed=small,modal=row;
        fixed.insert(1,R"("scene":"scene/cue",)");
        modal.insert(1,R"("modal":true,)");
        REQUIRE(blocked("two",fixed,modal));
        stack.Load({{"ui/panels/a",{"one",fixed}},{"ui/panels/b",{"two",row}}});
        REQUIRE(stack.Panels()[0].controls[0].y==180);
        for(const auto& c:stack.Panels()[1].controls)REQUIRE(c.y==132);
        auto large=small;
        large.replace(large.find("\"x\":"),large.find('}')-large.find("\"x\":"),R"("x":0,"y":48,"width":800,"height":552)");
        // Allow neither leaving the safe inset nor dropping a control. If the
        // small panel cannot fit, keep the prior scene layout intact.
        auto inset=R"({"format":1,"id":"row","safeInset":24,"controls":[{"type":"button","id":"b0","text":"B","action":"b","anchor":"br","x":0,"y":0,"width":54,"height":40}]})";
        large.insert(1,R"("modal":true,)");
        REQUIRE(blocked("two",large,inset));
        REQUIRE(stack.Panels().size()==2 && stack.Panels()[1].controls[0].y==132);
        auto tight=small;
        tight.replace(tight.find("\"x\":"),tight.find('}')-tight.find("\"x\":"),R"("x":0,"y":92,"width":800,"height":508)");
        tight.insert(1,R"("modal":true,)");
        stack.Load({{"ui/panels/a",{"one",tight}},{"ui/panels/b",{"two",row}}});
        // Tight pass between the reserved toggle and the full-width panel.
        for(const auto& c:stack.Panels()[1].controls)REQUIRE(c.y==48);
        stack.Load({{"ui/panels/one",{"one",small}},{"ui/panels/two",{"two",small}},
                    {"ui/panels/three",{"three",small}}});
        REQUIRE(stack.Panels()[0].controls[0].y==180);
        REQUIRE(stack.Panels()[1].controls[0].y==232);
        REQUIRE(stack.Panels()[2].controls[0].y==128);
    }
    return EXIT_SUCCESS;
}
