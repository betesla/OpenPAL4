#include "ui/game/ui_i18n.h"
#include "combat_rate.h"
#include "core/combat/combat_rate.h"
#include "dev_provider.h"
#include "live_input_settings.h"
#include "p0_bridge.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <SDL.h>
#include <optional>
#include <ostream>
#include <tuple>
#include <utility>

namespace pal4::mods {
namespace {
using Key=std::tuple<Uint32,Sint64,Sint64>;
struct Box {
    float x{},y{},w{},h{};
    bool hit(float a,float b)const{return a>=x && b>=y && a<x+w && b<y+h;}
};
enum class Button { Menu,Next,Select,Hints,Gamepad };
struct Item{
    Box box;
    std::size_t index;
    Button op;
    std::string label;
    unsigned option{};
    bool same(const Item& b)const{return index==b.index && op==b.op && option==b.option;}
};
constexpr auto none=std::size_t(-1);
struct Surface {
    float width,height,scale,left,top;
    explicit Surface(std::array<unsigned,2> v):width(float(v[0])),height(float(v[1])),
        scale(std::min(width/800.f,height/600.f)),left((width-800*scale)*.5f),top((height-600*scale)*.5f){}
    portable::OverlayRectangle rect(Box b)const{
        return {left+b.x*scale,top+b.y*scale,left+(b.x+b.w)*scale,top+(b.y+b.h)*scale};
    }
};
std::string pad(Uint8 key){
    switch(key){
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:return "Pad.LB";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:return "Pad.RB";
        case SDL_CONTROLLER_BUTTON_X:return "Pad.X";
        case SDL_CONTROLLER_BUTTON_Y:return "Pad.Y";
        default:return {};
    }
}
}
struct CombatRateControl::Impl {
    Rml::Context& context;
    std::string root;
    portable::UiReader reader;
    std::ostream& log;
    std::shared_ptr<portable::DrawOverlayView> overlay;
    std::optional<std::uint64_t> revision;
    rate::Bank bank;
    std::set<Key> pressed;
    std::optional<std::pair<Key,Item>> pointer;
    std::size_t menu=none;
    std::uint64_t until{};
    std::string hint;
    bool combat{},focused{true},report{};
    Impl(Rml::Context& c,const std::string& path,portable::UiReader r,std::ostream& out)
        :context(c),root(path),reader(std::move(r)),log(out){}
    void clear(){
        menu=none;pointer.reset();hint.clear();until=0;
    }
    void load(){
        revision=contentRevision;
        clear();
        bank.tracks.clear();
        const auto docs=SelectedContent("combat/rate/");
        if(docs.empty()){overlay.reset();return;}
        const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
        const auto& lock=status.at("lock");
        rate::Bank next;
        for(const auto& [key,source]:docs){
            rate::check(!source.author.empty() && source.generation==status.at("generation") &&
                        lock.at("resources").at(key)==source.package,"stale combat rate owner");
            auto settings=lock.contains("settings") && lock.at("settings").contains(source.package)
                ?lock.at("settings").at(source.package):Json::object();
            const auto effective=status.value("liveSettings",Json::object());
            if(effective.contains(source.package))settings=effective.at(source.package);
            next.add(key,source.package,Json::parse(source.text),settings);
            const auto revisions=status.value("liveRevisions",Json::object());
            if(revisions.contains(source.package))next.tracks.back().liveRevision=revisions.at(source.package);
            const auto& track=next.tracks.back();
            log<<"combat.rate loaded owner="<<track.owner<<" key="<<track.key<<" level="<<track.current().value
               <<" gamepad="<<track.gamepad<<" hints="<<track.hints<<'\n';
        }
        if(!overlay)overlay=rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& draw){draw();},
                rmlui::BitmapSizing::explicit_scale);
        bank=std::move(next);
        report=true;
    }
    void sync(bool active){
        if(!revision || *revision!=contentRevision){
            try{load();}
            catch(const std::exception& e){bank.tracks.clear();overlay.reset();log<<"combat.rate disabled "<<e.what()<<'\n';}
        }
        if(active!=combat){
            combat=active;clear();report=true;
            if(!bank.tracks.empty())log<<"combat.rate domain="<<(active?"combat":"inactive")<<'\n';
        }
    }
    void announce(const rate::Track& t,std::string_view source,std::uint64_t now){
        hint=t.title+"："+t.current().value+(t.transientLevel?portable::i18n::Tr("vkmod.rate.session_only"):"");
        until=t.hints?now+t.hintMs:0;
        report=true;
        log<<"combat.rate changed owner="<<t.owner<<" input="<<source<<" level="<<t.current().value
           <<" hints="<<t.hints<<" gamepad="<<t.gamepad<<" rate="<<bank.multiplier()<<std::endl;
    }
    std::vector<Item> items() const{
        std::vector<Item> out;
        float y=8;
        for(std::size_t i=0;i<bank.tracks.size();++i){
            const auto& t=bank.tracks[i];if(!t.panel)continue;
            out.push_back({{313,y,106,42},i,Button::Next,"[ "+t.current().value+" ]"});
            out.push_back({{420,y,68,42},i,Button::Menu,menu==i?portable::i18n::Tr("vkmod.rate.fold"):portable::i18n::Tr("vkmod.rate.expand")});
            y+=44;
        }
        if(menu!=none){
            const auto& t=bank.tracks[menu];
            for(unsigned k=0;k<t.levels.size();++k)
                out.push_back({{200+(k%4)*100.f,y+(k/4)*44.f,98,42},menu,Button::Select,
                               (k==t.index?"> ":"  ")+t.levels[k].value,k});
            y+=((t.levels.size()+3)/4)*44.f;
            out.push_back({{200,y,196,42},menu,Button::Hints,t.hints?portable::i18n::Tr("vkmod.rate.hints_on"):portable::i18n::Tr("vkmod.rate.hints_off")});
            out.push_back({{400,y,196,42},menu,Button::Gamepad,t.gamepad?portable::i18n::Tr("vkmod.rate.pad_on"):portable::i18n::Tr("vkmod.rate.pad_off")});
        }
        return out;
    }
    // Called only after a real user input edge, never while loading, drawing,
    // resolving a preview, sampling time, or repeating a held key.
    bool persistLevel(rate::Track& track,unsigned previous,std::uint64_t now,const SDL_Event& event){
        if(!track.persistLevel || track.index==previous)return true;
        Json reply;
        try {
            const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
            if(status.contains("error"))throw std::runtime_error("live status unavailable");
            const auto revisions=status.value("liveRevisions",Json::object());
            const Json expected=revisions.contains(track.owner)?revisions.at(track.owner):Json(nullptr);
            reply=live_input::write(event,track.owner,track.levelSetting,track.current().value,expected);
        }
        catch(const std::exception& e){
            track.index=previous;hint=portable::i18n::Tr("vkmod.rate.save_err");until=now+2500;
            log<<"combat.rate save failed owner="<<track.owner<<" error="<<e.what()<<std::endl;return false;
        }
        if(reply.contains("error")){
            const auto code=reply.at("error").value("code",std::string{});
            if(code=="live.readonly"){
                track.transientLevel=true;
                log<<"combat.rate transient owner="<<track.owner<<" reason=read-only trial"<<std::endl;
                return true;
            }
            track.index=previous;hint=portable::i18n::Tr("vkmod.rate.save_conflict");until=now+2500;
            log<<"combat.rate save rejected owner="<<track.owner<<" error="<<reply.at("error").dump()<<std::endl;
            return false;
        }
        for(auto& peer:bank.tracks)if(peer.owner==track.owner)peer.liveRevision=reply.at("revision");
        track.transientLevel=false;
        log<<"combat.rate setting staged owner="<<track.owner<<" key="<<track.levelSetting<<std::endl;
        return true;
    }
    void select(const Item& item,std::uint64_t now,const SDL_Event& event){
        auto& t=bank.tracks.at(item.index);
        const auto previous=t.index;
        switch(item.op){
            case Button::Menu:menu=menu==item.index?none:item.index;return;
            case Button::Next:t.cycle(1);break;
            case Button::Select:t.index=item.option;menu=none;break;
            case Button::Hints:t.hints=!t.hints;break;
            case Button::Gamepad:t.gamepad=!t.gamepad;break;
        }
        if(!persistLevel(t,previous,now,event))return;
        announce(t,"panel",now);
    }
    bool event(const SDL_Event& e,SDL_Window* window,std::uint64_t now){
        if(e.type==SDL_APP_WILLENTERBACKGROUND || e.type==SDL_APP_DIDENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
            clear();pressed.clear();focused=false;return false;
        }
        if(e.type==SDL_APP_DIDENTERFOREGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)){
            focused=true;return false;
        }
        if(e.type==SDL_CONTROLLERDEVICEREMOVED){
            std::erase_if(pressed,[&](const auto& k){return std::get<0>(k)==SDL_CONTROLLERBUTTONDOWN &&
                std::get<1>(k)==e.cdevice.which;});
            return false;
        }
        if(bank.tracks.empty() && pressed.empty())return false;
        bool down=false,repeat=false;
        std::string key;
        Key token{};
        float x=-1,y=-1;
        const bool touch=e.type==SDL_FINGERDOWN || e.type==SDL_FINGERUP;
        const bool mouse=e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP;
        if(touch || mouse){
            if(mouse && (e.button.button!=SDL_BUTTON_LEFT || e.button.which==SDL_TOUCH_MOUSEID))return false;
            down=e.type==SDL_FINGERDOWN || e.type==SDL_MOUSEBUTTONDOWN;
            token=touch?Key{SDL_FINGERDOWN,e.tfinger.touchId,e.tfinger.fingerId}:
                        Key{SDL_MOUSEBUTTONDOWN,e.button.which,e.button.button};
            if(overlay){
                int w=1,h=1;
                if(mouse)SDL_GetWindowSize(window,&w,&h);
                const Surface s(overlay->ViewportSize());
                if(s.scale>0 && w>0 && h>0){
                    x=((touch?e.tfinger.x:float(e.button.x)/w)*s.width-s.left)/s.scale;
                    y=((touch?e.tfinger.y:float(e.button.y)/h)*s.height-s.top)/s.scale;
                }
            }
        }else if(e.type==SDL_KEYDOWN || e.type==SDL_KEYUP){
            down=e.type==SDL_KEYDOWN;
            if(down && (e.key.keysym.mod & (KMOD_CTRL|KMOD_SHIFT|KMOD_ALT|KMOD_GUI)))return false;
            repeat=e.key.repeat!=0;
            token={SDL_KEYDOWN,0,e.key.keysym.sym};
            key=SDL_GetKeyName(e.key.keysym.sym);
        }else if(e.type==SDL_CONTROLLERBUTTONDOWN || e.type==SDL_CONTROLLERBUTTONUP){
            down=e.type==SDL_CONTROLLERBUTTONDOWN;
            token={SDL_CONTROLLERBUTTONDOWN,e.cbutton.which,e.cbutton.button};
            key=pad(e.cbutton.button);
        }else if(e.type==SDL_FINGERMOTION)
            return pressed.contains({SDL_FINGERDOWN,e.tfinger.touchId,e.tfinger.fingerId});
        else if(e.type==SDL_MOUSEMOTION)
            return pressed.contains({SDL_MOUSEBUTTONDOWN,e.motion.which,SDL_BUTTON_LEFT});
        else return false;
        if(!down){
            if(!pressed.erase(token))return false;
            if(pointer && token==pointer->first){
                auto item=std::move(pointer->second);pointer.reset();
                if(combat && focused && revision==contentRevision)
                    for(const auto& hit:items())if(item.same(hit) && hit.box.hit(x,y)){select(item,now,e);break;}
            }
            return true;
        }
        if(pressed.contains(token))return true;
        if(!combat || !focused || repeat || revision!=contentRevision)return false;
        if(touch || mouse){
            for(const auto& item:items())if(item.box.hit(x,y)){
                pressed.insert(token);
                if(!pointer)pointer=std::pair{token,item};
                return true;
            }
        }else for(auto& t:bank.tracks){
            if(const int delta=t.binding(key)){
                pressed.insert(token);const auto previous=t.index;t.cycle(delta);
                if(persistLevel(t,previous,now,e))announce(t,key,now);return true;
            }
        }
        return false;
    }
    void draw(std::uint64_t now){
        if(!combat || !overlay || bank.tracks.empty() || revision!=contentRevision)return;
        const Surface s(overlay->ViewportSize());
        if(!(s.scale>0))return;
        overlay->Clear();
        auto label=[&](Box b,const std::string& text){
            auto rect=s.rect(b);
            overlay->Text("system",text,rect,rect,1.f,s.scale);
        };
        for(const auto& item:items())label(item.box,item.label);
        if(now<until && menu==none){
            const auto extent=std::min(680.f,overlay->MeasureText("system",hint,s.scale)/s.scale+6);
            label({400-extent/2,std::max(112.f,8.f+44.f*bank.tracks.size()),extent,42},hint);
        }
        if(overlay->Pending())overlay->Render();
    }
};

CombatRateControl::CombatRateControl(Rml::Context& c,const std::string& root,portable::UiReader reader,std::ostream& log)
    :state_(std::make_unique<Impl>(c,root,std::move(reader),log)){}
CombatRateControl::~CombatRateControl()=default;
void CombatRateControl::sync(bool active){state_->sync(active);}
bool CombatRateControl::event(const SDL_Event& e,SDL_Window* w,std::uint64_t now){return state_->event(e,w,now);}
void CombatRateControl::draw(std::uint64_t now){state_->draw(now);}
void CombatRateControl::adjust(unsigned& steps,float& seconds){
    auto& state=*state_;
    if(!state.combat || !state.focused || state.bank.tracks.empty() || state.revision!=contentRevision)return;
    const auto count=steps;
    const auto dt=seconds;
    state.bank.adjust(steps,seconds);
    if(state.report && count && dt>0){
        state.report=false;
        state.log<<"combat.rate applied factor="<<state.bank.multiplier()<<" before="<<count<<'x'<<dt
                 <<" after="<<steps<<'x'<<seconds<<std::endl;
    }
}
}
