#include "ui/game/ui_i18n.h"
#include "app/mods/formation_control.h"
#include "app/mods/owned_mount.h"
#include "core/mods/scene_control.h"
#include "app/mods/party_bridge.h"
#include "core/mods/party.h"
#include "core/combat/formation_control.h"
#include "core/session/game_session.h"
#include "ui/rmlui/rmlui_system.h"
#include "ui/rmlui/equipment_display_text.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "content_provider.h"
#include "dev_provider.h"
#include "p0_bridge.h"
#include <SDL.h>
#include <RmlUi/Core.h>
#include <RmlUi/Core/MeshUtilities.h>
#include "core/characters/monster_scene_skills.h"
#include "core/inventory/equipment_inventory.h"
#include "core/resources/mounted_resource.h"
#include <ostream>
#include <variant>
#include <tuple>
#include <utility>

namespace pal4::mods {
namespace {
using formation::Input;
using formation::Page;
using Token=std::tuple<Uint32,Sint64,Sint64>;
enum class Hit {none,open,toggle,close};
SDL_GameControllerButton button(const std::string& name){
    if(name=="Pad.Y")return SDL_CONTROLLER_BUTTON_Y;
    if(name=="Pad.X")return SDL_CONTROLLER_BUTTON_X;
    return name=="Pad.LB"?SDL_CONTROLLER_BUTTON_LEFTSHOULDER:SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
}
struct Box {
    float x,y,w,h;
    bool has(float a,float b)const{return a>=x && b>=y && a<x+w && b<y+h;}
};
constexpr Box launcher{676,60,120,46},switcher{276,66,182,48},closer{458,66,72,48};
struct Surface {
    float w,h,s,x,y;
    explicit Surface(std::array<unsigned,2> v):w(float(v[0])),h(float(v[1])),
        s(std::min(w/800.f,h/600.f)),x((w-800*s)*.5f),y((h-600*s)*.5f){}
    portable::OverlayRectangle rect(Box b)const{
        return {x+b.x*s,y+b.y*s,x+(b.x+b.w)*s,y+(b.y+b.h)*s};
    }
};
}
struct FormationControl::Impl {
    Rml::Context& context;
    std::string root;
    portable::UiReader reader;
    std::ostream& log;
    portable::PlayerRoster* players{};
    portable::formation_detail::PoseLease pose;
    std::optional<std::uint64_t> revision;
    std::shared_ptr<portable::DrawOverlayView> overlay;
    std::optional<formation::Policy> policy;
    formation::Selector selector{false};
    std::set<Token> keys,captured;
    std::optional<std::pair<Token,Hit>> pointer;
    bool tray{},focused{true},fieldReady{},neutralRequired{true};
    std::uint64_t until{};
    std::string hint,owner;
    Impl(Rml::Context& ctx,const std::string& path,portable::UiReader r,std::ostream& out)
        :context(ctx),root(path),reader(std::move(r)),log(out){}
#include "app/mods/formation_recruit.inc"
#include "app/mods/formation_mount.inc"
    ~Impl(){cancelCast();}
    void unload(){
        recruit.clear();expanded=false;
        cancelCast();previousMap.clear();resetGear();releaseArt();
        policy.reset();selector=formation::Selector(false);pose.reset();
        keys.clear();pointer.reset();tray=false;until=0;players=nullptr;
        neutralRequired=true;fieldReady=false;
    }
    void load(){
        unload();revision=contentRevision;selectLoad();
        const auto source=GetContent(formation::resource);
        if(!source){overlay.reset();return;}
        const auto base=GetContent(formation::lineupResource);
        const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
        auto& lock=status.at("lock");
        formation::expect(base && !source->author.empty() && source->generation==status.at("generation") &&
              source->generation==base->generation && source->package==base->package &&
              lock.at("resources").at(formation::resource)==source->package,"stale formation controller");
        owner=source->package;
        policy=formation::parse(Json::parse(source->text),ReadFormation(Json::parse(base->text)),lock.at("settings").at(owner));
        selector=formation::Selector(policy->initial);
        selector.focus(focused);
        if(!overlay)overlay=rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& draw){draw();},
            rmlui::BitmapSizing::explicit_scale);
        log<<"formation.control loaded owner="<<owner<<" seats="<<policy->modes[selector.selected].seats<<'\n';
    }
    void publish(){
        if(!players || !policy || selector.page==Page::battle || selector.page==Page::inactive)return;
        auto lineup=players->BattleLineup();
        const auto& mode=policy->modes[selector.applied];
        if(lineup.Temporary() || !lineup.guests.empty() ||
           (lineup.limit!=policy->modes[0].seats && lineup.limit!=policy->modes[1].seats)){
            pose.reset();return;
        }
        if(lineup.limit!=mode.seats){
            lineup.limit=mode.seats;
            players->SetCombatLineup(lineup);
            log<<"formation.control applied owner="<<owner<<" seats="<<lineup.limit<<'\n';
        }
        const auto& slots=players->Slots();
        const auto count=std::count_if(slots.begin(),slots.end(),[](const auto& s){return s.inventory_enabled;});
        if(mode.layout && count>=mode.seats){
            if(!pose.players)log<<"formation.control stage layout seats="<<mode.seats<<" roster="<<count<<'\n';
            pose.publish(*players,mode.seats,*mode.layout);
        }else pose.reset();
    }
    bool neutral()const{
        if(!keys.empty() || SDL_GetMouseState(nullptr,nullptr)&SDL_BUTTON_LMASK)return false;
        for(int i=0;i<SDL_NumJoysticks();i++){
            auto* pad=SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            if(pad && SDL_GameControllerGetButton(pad,button(policy->button)))return false;
        }
        const auto scan=SDL_GetScancodeFromKey(SDL_GetKeyFromName(policy->key.c_str()));
        return scan==SDL_SCANCODE_UNKNOWN || !SDL_GetKeyboardState(nullptr)[scan];
    }
    void enter(Page next){
        if(selector.page!=next){pointer.reset();selector.enter(next);}
    }
    void sync(portable::ChapterHost& h,bool active,sdl_game::RmlChapterSystemPresentation* system){
        if(!revision || *revision!=contentRevision)load();
        syncRecruit(h,active && !system);
        selectSync(h,active,system);
        if(!policy)return;
        if(!active || !h.application_states || !h.players.Prepared()){
            enter(Page::inactive);pose.reset();players=nullptr;tray=false;until=0;return;
        }
        players=&h.players;
        const auto state=h.application_states->CurrentStateId().value_or(0);
        fieldReady=state==1 && !system && h.controller.State().enabled && h.scene_ui.hud_visible;
        if(!fieldReady)tray=false;
        if(state==3)enter(Page::battle);
        else if(system){
            const auto panel=system->Observe();
            enter(panel.selected==1 && panel.visibleRoleCards?Page::queue:Page::inactive);
        }else if(state==1)enter(tray?Page::queue:Page::field);
        else enter(Page::inactive);
        if(focused && (neutralRequired || (selector.page==Page::queue && !selector.armed)) && neutral()){
            neutralRequired=false;selector.observeNeutral(true);
        }
        publish();
    }
    void toggle(Input input,std::uint64_t now){
        if(!selector.toggle(input))return;
        const bool later=selector.page==Page::battle;
        hint=later?portable::i18n::Trf("vkmod.companion.next",{policy->title,std::to_string(policy->modes[selector.selected].seats)}):portable::i18n::Trf("vkmod.companion.seats",{policy->title,std::to_string(policy->modes[selector.selected].seats)});
        until=now+2000;
        log<<"formation.control changed owner="<<owner<<" input="<<
            (input==Input::keyboard?policy->key:input==Input::pad?policy->button:"pointer")
           <<" seats="<<policy->modes[selector.selected].seats<<" deferred="<<later<<std::endl;
        publish();
    }
    Hit hit(float x,float y)const{
        if(selector.page==Page::field && fieldReady && policy->fieldButton && launcher.has(x,y))return Hit::open;
        if(selector.page==Page::queue && selector.armed){
            if(switcher.has(x,y))return Hit::toggle;
            if(tray && closer.has(x,y))return Hit::close;
        }
        return Hit::none;
    }
    bool event(const SDL_Event& e,SDL_Window* window,std::uint64_t now){
        if(e.type==SDL_APP_WILLENTERBACKGROUND || e.type==SDL_APP_DIDENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
            focused=false;selector.focus(false);tray=false;pointer.reset();neutralRequired=true;
            cancelCast();resetGear();
            keys.clear();captured.clear();return false;
        }
        if(e.type==SDL_APP_DIDENTERFOREGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)){
            focused=true;selector.focus(true);neutralRequired=true;return false;
        }
        if(e.type==SDL_CONTROLLERDEVICEREMOVED){
            const auto gone=[&](const auto& token){return std::get<0>(token)==SDL_CONTROLLERBUTTONDOWN &&
                std::get<1>(token)==e.cdevice.which;};
            std::erase_if(keys,gone);std::erase_if(captured,gone);return false;
        }
        if(!policy && !choosing && recruit.empty() && captured.empty())return false;
        bool down=false;
        const bool pad=e.type==SDL_CONTROLLERBUTTONDOWN || e.type==SDL_CONTROLLERBUTTONUP;
        const bool keyboard=e.type==SDL_KEYDOWN || e.type==SDL_KEYUP;
        const bool mouse=e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP;
        const bool touch=e.type==SDL_FINGERDOWN || e.type==SDL_FINGERUP;
        Token token{};
        if(pad){token={SDL_CONTROLLERBUTTONDOWN,e.cbutton.which,e.cbutton.button};down=e.type==SDL_CONTROLLERBUTTONDOWN;}
        else if(keyboard){token={SDL_KEYDOWN,0,e.key.keysym.sym};down=e.type==SDL_KEYDOWN;}
        else if(mouse){
            if(e.button.which==SDL_TOUCH_MOUSEID || e.button.button!=SDL_BUTTON_LEFT)return false;
            token={SDL_MOUSEBUTTONDOWN,e.button.which,e.button.button};down=e.type==SDL_MOUSEBUTTONDOWN;
        }else if(touch){token={SDL_FINGERDOWN,e.tfinger.touchId,e.tfinger.fingerId};down=e.type==SDL_FINGERDOWN;}
        else if(e.type==SDL_FINGERMOTION)return captured.contains({SDL_FINGERDOWN,e.tfinger.touchId,e.tfinger.fingerId});
        else if(e.type==SDL_MOUSEMOTION){
            if(choosing && focused && overlay && window){
                int w=1,h=1;SDL_GetWindowSize(window,&w,&h);const Surface s(overlay->ViewportSize());
                if(w>0 && h>0 && s.s>0){
                    selectHoverX=(float(e.motion.x)/w*s.w-s.x)/s.s;
                    selectHoverY=(float(e.motion.y)/h*s.h-s.y)/s.s;
                }
            }
            return captured.contains({SDL_MOUSEBUTTONDOWN,e.motion.which,SDL_BUTTON_LEFT});
        }
        else return false;
        if(!down){
            keys.erase(token);
            if(!captured.erase(token))return false;
            if(!pointer || token!=pointer->first)return true;
        }else if(captured.contains(token))return true;
        if(down && recruitEvent(e,window,token))return true;
        if(down && selectEvent(e,window,token))return true;
        if(!policy || !focused || revision!=contentRevision)return !down;
        if(pad || keyboard){
            if(pad && e.cbutton.button!=button(policy->button))return false;
            if(keyboard && (e.key.keysym.sym!=SDL_GetKeyFromName(policy->key.c_str()) || e.key.repeat ||
               (e.key.keysym.mod & (KMOD_CTRL|KMOD_SHIFT|KMOD_ALT|KMOD_GUI))))return false;
            if(!keys.insert(token).second || neutralRequired || selector.page==Page::inactive)return false;
            if(pad && (selector.page!=Page::queue || !selector.armed))return false;
            captured.insert(token);toggle(pad?Input::pad:Input::keyboard,now);return true;
        }
        if(selector.page==Page::battle || selector.page==Page::inactive || !overlay || neutralRequired)return !down;
        int w=1,h=1;
        if(mouse)SDL_GetWindowSize(window,&w,&h);
        const Surface s(overlay->ViewportSize());
        if(!(s.s>0) || w<=0 || h<=0)return !down;
        const auto item=hit(((touch?e.tfinger.x:float(e.button.x)/w)*s.w-s.x)/s.s,
                            ((touch?e.tfinger.y:float(e.button.y)/h)*s.h-s.y)/s.s);
        if(down){
            if(item==Hit::none)return false;
            captured.insert(token);
            if(!pointer)pointer=std::pair{token,item};
        }else{
            const auto prior=pointer->second;pointer.reset();
            if(item!=prior)return true;
            if(item==Hit::toggle)toggle(Input::pointer,now);
            else {tray=item==Hit::open;enter(tray?Page::queue:Page::field);}
        }
        return true;
    }
    void draw(std::uint64_t now){
        drawRecruit();
        drawSelect();
        if(!overlay || !policy || revision!=contentRevision || selector.page==Page::inactive)return;
        Surface s(overlay->ViewportSize());
        if(!(s.s>0))return;
        overlay->Clear();
        auto label=[&](Box box,const std::string& message){
            auto rect=s.rect(box);
            overlay->Text("system",message,rect,rect,1.f,s.s);
        };
        const auto seats=std::to_string(policy->modes[selector.selected].seats);
        if(selector.page==Page::field && fieldReady && policy->fieldButton)label(launcher,portable::i18n::Trf("vkmod.companion.lineup",{seats}));
        if(selector.page==Page::queue){
            label(switcher,portable::i18n::Trf("vkmod.companion.switch",{policy->title,seats}));
            if(tray)label(closer,portable::i18n::Tr("vkmod.companion.fold"));
        }
        if(now<until)label({291,157,312,40},hint);
        if(overlay->Pending())overlay->Render();
    }
};
FormationControl::FormationControl(Rml::Context& c,const std::string& path,portable::UiReader reader,std::ostream& log)
    :state_(std::make_unique<Impl>(c,path,std::move(reader),log)){}
FormationControl::~FormationControl()=default;
void FormationControl::sync(portable::ChapterHost& h,bool active,sdl_game::RmlChapterSystemPresentation* menu){
    try{state_->sync(h,active,menu);}
    catch(const std::exception& e){
        state_->unload();state_->log<<"formation.control disabled "<<e.what()<<std::endl;
    }
}
bool FormationControl::event(const SDL_Event& e,SDL_Window* w,std::uint64_t now){return state_->event(e,w,now);}
void FormationControl::draw(std::uint64_t now){state_->draw(now);}
}
