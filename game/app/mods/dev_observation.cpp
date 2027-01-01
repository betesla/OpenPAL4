#include "dev_observation.h"
#include "display_policy.h"
#include "live_state.h"
#include "scene_wallet.h"
#include "app/mods/content_provider.h"
#include "core/mods/display_contract.h"
#include "core/session/display_report.h"
#include "app/sdl/mod_ui.h"
#include "core/session/game_session.h"
#include "core/session/presented_camera.h"
#include "core/scripting/script_state_name.h"
#include "ui/rmlui/views/viewport.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pal4::mods {
DisplayRequest BeginDisplayPolicy(){
    auto source=GetContent("render/display");
    auto p=source?DisplayPolicy::Parse(nlohmann::json::parse(source->text)):DisplayPolicy{};
    portable::displayReport={p.samples,0,0,p.crop,p.required};
    return {p.samples,p.required,p.crop};
}
}

namespace pal4::mods::preview {
namespace {
using Json = nlohmann::json;
using Box = std::array<float,4>; // x,y,width,height in the shared 800x600 canvas
struct Region {std::string page,name;Box bounds;};
const char* waitName(portable::ScriptWaitKind kind) {
    using K=portable::ScriptWaitKind;
    switch(kind){
        case K::delay:return "delay";
        case K::external:return "external";
        case K::entry:return "entry";
        default:return "none";
    }
}
std::string pageName(Rml::ElementDocument* doc){
    if(!doc)return {};
    std::string s=doc->GetSourceURL();
    return s.substr(s.find_last_of("/\\")+1);
}
Json element(Rml::Element* e){
    for(;e;e=e->GetParentNode()){
        const auto name=e->GetAttribute<Rml::String>("data-name","");
        if(!name.empty() || !e->GetId().empty())
            return {{"page",pageName(e->GetOwnerDocument())},{"name",name.empty()?e->GetId():name},
                    {"disabled",e->IsPseudoClassSet("disabled")}};
    }
    return nullptr;
}
Box intersect(Box a,Box b){
    const float x=std::max(a[0],b[0]),y=std::max(a[1],b[1]);
    return {x,y,std::max(0.f,std::min(a[0]+a[2],b[0]+b[2])-x),
                std::max(0.f,std::min(a[1]+a[3],b[1]+b[3])-y)};
}
bool area(const Box& b){return b[2]>0 && b[3]>0;}
bool contains(const Box& r,float x,float y){
    return r[0]<=x && r[1]<=y && x<r[0]+r[2] && y<r[1]+r[3];
}
void collect(Rml::Element& e,const std::string& page,const rmlui::UiViewport& v,
             std::vector<Region>& regions,Json& hud,int& budget){
    if(budget<=0 || !e.IsVisible())return;
    --budget;
    const auto name=e.GetAttribute<Rml::String>("data-name",e.GetId());
    const auto count=e.GetNumChildren();
    if(!name.empty()){
        const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border),s=e.GetBox().GetSize(Rml::BoxArea::Border);
        const auto bounds=v.ToSourceRectangle(p.x,p.y,s.x,s.y);
        // Do not turn a transparent full-canvas layout container into an obstacle.
        if(area(bounds) && !(count && bounds[2]>=799 && bounds[3]>=599)){
            hud.push_back({{"page",page},{"name",name},{"rect",bounds},
                           {"disabled",e.IsPseudoClassSet("disabled")},{"focus",e.IsPseudoClassSet("focus")}});
            if(area(intersect(bounds,{0,0,800,600})))regions.push_back({page,name,bounds});
        }
    }
    for(int i=0;i<count && budget>0;++i)collect(*e.GetChild(i),page,v,regions,hud,budget);
}
}

Json ReadScene(const portable::ChapterHost& h,bool ready){
    const auto& map=h.world_map.View();
    const auto* vm=h.game.get();
    Json s={{"world",h.arena?h.arena->description.world:""},{"name",h.arena?h.arena->description.scene:""},
            {"story",h.game_globals[0]},{"script",vm?portable::ScriptStateName(vm->State()):"unloaded"},
            {"depth",vm?vm->Depth():0},{"state",h.application_states?int(h.application_states->CurrentStateId().value_or(0)):0},
            {"ready",ready},{"waiting",vm && vm->State()==portable::ScriptState::suspended},
            {"waitKind",vm?waitName(vm->WaitKind()):"none"},{"hud",h.scene_ui.hud_visible},
            {"map",map.visible},{"flying",map.flying}};
    if(vm){
        s["context"]=std::to_string(vm->TopId());
        if(const auto token=vm->Pending())
            s["pending"]={{"context",std::to_string(token->context)},{"sequence",std::to_string(token->sequence)}};
    }
    if(map.visible){
        s["marker"]=map.marker;
        if(map.pending)s["destination"]=*map.pending;
    }
    const auto& n=live::node;
    const auto& stage=live::stage;
    auto& ext=s["extensions"];
    ext["node"]={{"key",n.key},{"owner",n.owner},{"operation",n.why},{"step",n.step},{"room",n.room}};
    ext["scene"]={{"key",stage.key},{"owner",stage.owner},{"actors",stage.actors},{"ms",stage.ms},{"marker",stage.marker}};
    ext["view"]=live::view;
    if(auto w=venue::live;w && w->host==&h)
        ext["ledger"]={{"reserved",w->held},{"owner",w->lastOwner},{"receipt",w->lastReceipt}};
    return s;
}

Json ReadVisual(const portable::ChapterHost& h,const sdl_game::ModUi& ui,Rml::Context& ctx,int width,int height){
    const auto dim=ctx.GetDimensions();
    Json out={{"schema",1},{"canvas",{800,600}},{"viewport",{dim.x,dim.y}},{"image",{width,height}},
              {"camera",nullptr},{"modFocus",ui.HasFocus()},{"pointerHeld",ui.Capturing()},
              {"modDrawn",ui.Drawn()},{"modVisible",ui.Panels().Visible()},{"rmlFocus",element(ctx.GetFocusElement())},
              {"controls",Json::array()},{"regions",Json::array()},{"truncated",false}};
    const auto& record=portable::presentedCamera;
    const auto& display=portable::displayReport;
    out["display"]={{"requested",display.requested},{"active",display.active},{"mask",display.mask},
                    {"reason",display.reason()},{"crop",display.crop},{"required",display.required}};
    if(record.observed){
        const auto& c=record.camera;
        out["camera"]={{"source",record.stage?"stage":"scene"},{"eye",c.eye},{"forward",c.at},
                       {"right",c.right},{"up",c.up},{"near",c.nearPlane},{"far",c.farPlane},{"window",c.viewWindow}};
    }
    if(h.players.Prepared() && h.controller.Initialized() && h.controller.State().actor){
        const auto index=*h.controller.State().actor;
        out["actor"]={{"slot",index},{"position",h.players.Slots().at(index).position}};
    }
    if(dim.x<=0 || dim.y<=0){out["truncated"]=true;return out;}
    const rmlui::UiViewport v(dim.x,dim.y);
    out["origin"]=v.ToPixels(0,0);out["scale"]=v.Scale();
    std::vector<Region> regions;
    int budget=8192;
    for(int i=0;i<ctx.GetNumDocuments() && budget>0;++i){
        auto* doc=ctx.GetDocument(i);
        if(doc && doc->IsVisible())collect(*doc,pageName(doc),v,regions,out["regions"],budget);
    }
    out["truncated"]=budget==0;
    auto describe=[&](Box b){
        const float x=b[0]+b[2]*.5f,y=b[1]+b[3]*.5f;
        const auto p=v.ToPixels(x,y);
        Json item={{"rect",b},{"center",{x,y}},{"rmlHit",element(ctx.GetElementAtPoint({p[0],p[1]}))},
                   {"overlap",Json::array()}};
        for(const auto& region:regions){
            const auto cut=intersect(region.bounds,b);
            if(area(cut))item["overlap"].push_back({{"page",region.page},{"name",region.name},
                {"rect",cut},{"center",contains(cut,x,y)}});
        }
        return item;
    };
    if(ui.Drawn())out["toggle"]=describe(sdl_game::ModUi::ToggleBounds);
    if(ui.Drawn() && ui.Panels().Visible()){
        int index=0;
        for(const auto& panel:ui.Panels().Panels())for(const auto& c:panel.controls){
            auto item=describe({c.x,c.y,c.width,c.height});
            item["owner"]=panel.owner;item["panel"]=panel.id;item["id"]=c.id;item["text"]=c.text;
            item["focus"]=ui.HasFocus() && ui.Panels().Focus()==index;
            item["selected"]=ui.Panels().Focus()==index++;
            // Input dispatch precedes the HUD even when an RML control paints over
            // the button. Run the real down/up algorithm on a private copy; never
            // invoke a guest or change real focus on an inspection.
            auto probe=ui.Panels();
            const float x=c.x+.5f*c.width,y=c.y+.5f*c.height;
            bool hit=false;
            if(!ui.Capturing() && probe.Pointer(x,y,true,false,{}))
                probe.Pointer(x,y,false,true,[&](auto owner,auto handler,auto value){
                    hit=owner==panel.owner && handler==c.handler && value==c.value && probe.Focus()==index-1;
                });
            item["hit"]=hit;
            out["controls"].push_back(std::move(item));
        }
    }
    return out;
}
}
