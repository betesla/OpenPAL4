#include "../../core/extensions/presentation/render_hold.h"
#include "core/mods/frame_control_file.h"
#include <iostream>

using namespace pal4::mods::controls;
using Mode=Plan::Mode;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){
    auto pause=Document::parse(R"({"id":"hold","effect":"clock","key":"F11","setting":"trigger"})");
    auto step=Document::parse(R"({"id":"one","effect":"step","key":"F11","setting":"trigger","flipShift":true,"target":"hold"})");
    auto visibility=Document::parse(R"({"id":"clean","effect":"visibility","key":"F10","keep":["commands","selection","menuPointer"],"touch":{"x":280,"y":8,"width":80,"height":40,"label":"UI"}})");
    Document settings={{"first",{{"trigger","CTRL+Shift+f3"}}},{"second",{{"trigger","unsupported"}}}};
    const auto parse=[&](const Document& d,const char* id){return ParseRule(d,id,settings);};
    Gates gates({parse(pause,"first"),parse(step,"first"),parse(pause,"second"),
                 parse(step,"second"),parse(visibility,"first")});
    require(gates.lookup(*ParseChord("shift+ctrl+F3"))==0 && gates.lookup(*ParseChord("CTRL+f3"))==1,"invert shift");
    require(gates.lookup(*ParseChord("F11"))==2 && gates.lookup(*ParseChord("Shift+F11"))==3,"fallback");
    using pal4::presentation::RenderHold;
    require(!RenderHold::CanReuse(1,1,1,2),"normal frames need an update");
    {
        const RenderHold held(true);
        require(RenderHold::CanReuse(1,1,1,2),"present the last complete pose");
        require(!RenderHold::CanReuse(2,1,3,2) && !RenderHold::CanReuse(1,1,1,1),"reject stale pose");
        {const RenderHold tick(false);require(!RenderHold::CanReuse(1,1,1,2),"nested tick");}
        require(RenderHold::CanReuse(1,1,1,2),"resume outer hold");
    }
    require(!RenderHold::CanReuse(1,1,1,2),"hold does not leak");
    require(!ParseChord("Shift+Shift+A") && !ParseChord("Ctrl+"),"reject ambiguous modifier");
    require(gates.next(true).mode==Mode::Normal && !gates.hit(360,10) && gates.hit(281,20)==4,"hit rectangle");
    gates.trigger(4);
    require(gates.visible(Layer::CombatSelection) && gates.visible(Layer::CombatCommands) &&
            !gates.visible(Layer::Interface) && !gates.visible(Layer::Results) &&
            !gates.visible(Layer::CombatValues) && gates.next(true).mode==Mode::Normal,"visibility independent");
    gates.trigger(4);require(!gates.hidden(),"restore");
    gates.trigger(1);gates.trigger(0);gates.trigger(2);
    require(gates.next(true).mode==Mode::Hold,"no queued step while running");
    gates.trigger(1);require(gates.next(true).mode==Mode::Hold,"second owner still paused");
    gates.trigger(3);require(gates.next(false).mode==Mode::Hold,"modal pause wins");
    require(gates.next(true).mode==Mode::One && gates.next(true).mode==Mode::Hold,"exactly one slice");
    gates.trigger(0);require(gates.paused(),"independent resume");
    gates.clear();require(!gates.paused() && !gates.hidden(),"unload clears leases");
    auto full=visibility;
    full["key"]="P";full.erase("keep");full.erase("touch");
    Gates combined({parse(visibility,"first"),parse(full,"second")});
    combined.trigger(0);combined.trigger(1);require(combined.hidden()==all,"mask composition");
    combined.trigger(1);require(combined.visible(Layer::CombatCommands) && !combined.visible(Layer::Results),"restore earlier mask");
    Document lock={{"resources",{{"presentation/controls/screen","test.screen"},{"combat/formation-control","test.lineup"}}},
                   {"settings",{{"test.screen",{{"key","F10"}}}}}};
    visibility["setting"]="key";
    const auto get=[&](const std::string& name,const std::string&)->std::string{
        return name=="combat/formation-control"?std::string(R"({"keyboard":"F10"})"):
            Document{{"format",1},{"actions",Document::array({visibility})}}.dump();
    };
    bool blocked=false;
    try{(void)Read(lock,get);}catch(const std::invalid_argument& e){
        const std::string msg=e.what();blocked=msg.find("test.lineup")!=msg.npos && msg.find("F10")!=msg.npos;
    }
    require(blocked,"cross-owner chord conflict");
    lock["settings"]["test.screen"]["key"]="Alt+F10";
    require(Read(lock,get).size()==1,"resolve by rebinding");
    lock["resources"]["interaction/combat"]="test.command";
    lock["settings"]["test.screen"]["key"]="Alt+F9";
    blocked=false;
    try{(void)Read(lock,[&](const std::string& key,const std::string& owner){
        return key=="interaction/combat"?std::string(R"({"binding":"F9"})"):get(key,owner);
    });}catch(const std::invalid_argument& e){blocked=std::string(e.what()).find("test.command")!=std::string::npos;}
    require(blocked,"cross-owner interaction binding");
    auto capture=Document::parse(R"({"id":"still","effect":"capture","key":"F11","source":"scene"})");
    require(parse(capture,"first").shot.cleanScene,"clean capture source lost");
    capture["condition"]="camera-active";require(parse(capture,"first").cameraActive,"camera capture condition lost");
    capture.erase("source");require(!parse(capture,"first").shot.cleanScene,"legacy capture source changed");
    capture["source"]="invalid";blocked=false;
    try{(void)parse(capture,"first");}catch(const std::invalid_argument&){blocked=true;}
    require(blocked,"unknown capture source accepted");
    pause["source"]="scene";blocked=false;
    try{(void)parse(pause,"first");}catch(const std::invalid_argument&){blocked=true;}
    require(blocked,"non-capture source accepted");
    require(!pass,"initial renderer state");
    {Submission scope(true);require(pass,"retained layer");{Submission inner(false);require(!pass,"block");}
    require(pass,"nested restore");}
    require(!pass,"restore renderer");
    std::cout<<"PASS frame controls, leases, chord conflicts and visibility restoration\n";
}
