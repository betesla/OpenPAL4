#pragma once
#include "app/mods/player_commands.h"
#include <algorithm>
#include "ui/rmlui/views/draw_overlay_view.h"
#include "app/mods/p0_bridge.h"
#include "ui/rmlui/views/prompt_view.h"
#include <SDL.h>
#include <ostream>
#include <utility>
namespace pal4::mods {
// The SDL owner precedes normal combat key dispatch. Only captures a trigger
// when the native dialog stack is empty, and never owns a replacement battle.
class InteractionController {
    struct Box {
        float x,y,w,h;
        bool hit(float px,float py)const{return px>=x && px<x+w && py>=y && py<y+h;}
    };
    static constexpr Box offer{655,114,141,44},nextLeader{678,109,116,44};
    std::shared_ptr<portable::PromptView> dialog;
    std::uint64_t order{};
    struct Canvas {
        float s,l,t;
        explicit Canvas(std::array<unsigned,2> sz):s(std::min(sz[0]/800.f,sz[1]/600.f)),
            l((sz[0]-800*s)*.5f),t((sz[1]-600*s)*.5f){}
        portable::OverlayRectangle bounds(Box b)const{
            return {l+s*b.x,t+s*b.y,l+s*(b.x+b.w),t+s*(b.y+b.h)};
        }
    };
    Rml::Context& context;
    std::string root;
    portable::UiReader reader;
    std::ostream& trace;
    std::shared_ptr<portable::DrawOverlayView> view;
    interaction::Rules rules;
    std::optional<std::uint64_t> revision;
    std::uint64_t showing{};
    enum class Press {none,open,dialog,rotate};
    Press pressed{};
    SDL_FingerID finger{};
    bool battle{},town{},touch{};
    void reload(){
        if(dialog){dialog->SetPresented(false);dialog.reset();}
        interaction::current=nullptr;showing=0;pressed=Press::none;
        ++interaction::revision;
        revision=contentRevision;
        interaction::Rules parsed;
        const bool any=ReadMountedInteractions(parsed);
        rules=std::move(parsed);
        if(!any){view.reset();return;}
        if(!view && (!rules.command.empty() || rules.rotate))
            view=rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& fn){fn();},rmlui::BitmapSizing::explicit_scale);
        interaction::current=&rules;
    }
    interaction::Fight* fight()const{
        auto* f=interaction::Fight::active;
        return battle && f && f->victory && !f->pending && !f->forced && f->phase()>=1 && f->phase()<=5 ? f : nullptr;
    }
    void decide(bool accept){
        auto* f=fight();
        const bool ok=accept && f && f->serial==showing && f->request(rules.rank);
        showing=0;pressed=Press::none;
        if(dialog)dialog->SetPresented(false);
        trace<<"interaction combat "<<(ok?"confirmed":"cancelled")<<" rank="<<rules.rank<<std::endl;
    }
public:
    InteractionController(Rml::Context& c,const std::string& path,portable::UiReader r,std::ostream& log):
        context(c),root(path),reader(std::move(r)),trace(log){}
    ~InteractionController(){if(interaction::current==&rules)interaction::current=nullptr;}
    bool modal()const{return showing!=0;}
    void sync(bool combat,bool field,std::string_view world){
        if(!revision || *revision!=contentRevision){
            try{reload();}catch(const std::exception& e){
                view.reset();rules={};trace<<"interaction policy disabled "<<e.what()<<std::endl;
            }
        }
        battle=combat && !rules.command.empty();
        town=field && rules.rotate && rules.accepts(world);
        if(showing && (!fight() || fight()->serial!=showing))decide(false);
        if(auto* f=interaction::Fight::active;f && f->pending)f->pump();
    }
    template<class Observe>
    bool event(const SDL_Event& e,SDL_Window* window,bool& rotate,Observe eligible){
        if(!view || revision!=contentRevision)return false;
        if((e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
           e.type==SDL_APP_WILLENTERBACKGROUND){
            if(showing)decide(false);
            pressed=Press::none;return false;
        }
        auto open=[&]{
            auto* f=fight();
            if(!f || !eligible(rules))return false;
            if(!dialog){
                dialog=rmlui::CreatePromptView(context,root,reader,portable::PromptKind::common,[this]{return ++order;});
                dialog->SetVisible(portable::PromptControl::ok,false);
                dialog->BindInput([this](bool key,std::uint32_t value){
                    const bool yes=key?value==28u:value==std::uint32_t(portable::PromptControl::yes);
                    const bool no=key?value==1u:value==std::uint32_t(portable::PromptControl::no);
                    if(showing && (yes || no))decide(yes);
                });
            }
            dialog->SetText(rules.prompt);
            portable::LayoutGamePrompt(*dialog);
            dialog->SetPresented(true);
            showing=f->serial;
            trace<<"interaction combat prompt phase="<<f->phase()<<std::endl;
            return true;
        };
        if(e.type==SDL_KEYDOWN || e.type==SDL_KEYUP){
            if(showing){
                if(e.type==SDL_KEYDOWN && !e.key.repeat){
                    if(e.key.keysym.sym==SDLK_ESCAPE || e.key.keysym.sym==SDLK_AC_BACK)decide(false);
                    else if(e.key.keysym.sym==SDLK_RETURN || e.key.keysym.sym==SDLK_KP_ENTER)decide(true);
                }
                return true;
            }
            return battle && e.type==SDL_KEYDOWN && !e.key.repeat &&
                (e.key.keysym.sym==SDL_GetKeyFromName(rules.binding.c_str()) ||
                 (rules.binding=="Escape" && e.key.keysym.sym==SDLK_AC_BACK)) && open();
        }
        const bool mouse=e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP;
        const bool tip=e.type==SDL_FINGERDOWN || e.type==SDL_FINGERUP;
        if(showing && (e.type==SDL_MOUSEMOTION || e.type==SDL_FINGERMOTION)){
            const auto sz=view->ViewportSize();Canvas surface(sz);
            int w=1,h=1;if(e.type==SDL_MOUSEMOTION)SDL_GetWindowSize(window,&w,&h);
            if(surface.s>0 && w>0 && h>0)dialog->PointerMove(
                ((e.type==SDL_MOUSEMOTION?float(e.motion.x)/w:e.tfinger.x)*sz[0]-surface.l)/surface.s,
                ((e.type==SDL_MOUSEMOTION?float(e.motion.y)/h:e.tfinger.y)*sz[1]-surface.t)/surface.s);
            return true;
        }
        if(!mouse && !tip)return showing && (e.type==SDL_MOUSEMOTION || e.type==SDL_FINGERMOTION ||
             e.type==SDL_MOUSEWHEEL || e.type==SDL_CONTROLLERBUTTONDOWN || e.type==SDL_CONTROLLERBUTTONUP);
        if(mouse && (e.button.which==SDL_TOUCH_MOUSEID || e.button.button!=SDL_BUTTON_LEFT))return modal();
        int w=1,h=1;if(mouse)SDL_GetWindowSize(window,&w,&h);
        const auto sz=view->ViewportSize();
        const Canvas surface(sz);
        if(!w || !h || !(surface.s>0))return modal();
        float x=((tip?e.tfinger.x:float(e.button.x)/w)*sz[0]-surface.l)/surface.s;
        float y=((tip?e.tfinger.y:float(e.button.y)/h)*sz[1]-surface.t)/surface.s;
        const auto item=showing?Press::dialog:
            fight()&&offer.hit(x,y)?Press::open:town&&nextLeader.hit(x,y)?Press::rotate:Press::none;
        if(e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_FINGERDOWN){
            if(pressed!=Press::none)return true;
            if(item==Press::none)return modal();
            if(item==Press::open && !eligible(rules))return false;
            pressed=item;touch=tip;if(tip)finger=e.tfinger.fingerId;
            if(item==Press::dialog){dialog->PointerMove(x,y);dialog->PointerDown();}
            return true;
        }
        if(pressed==Press::none || touch!=tip || (tip && finger!=e.tfinger.fingerId))return modal();
        const auto prev=std::exchange(pressed,Press::none);
        if(item==prev){
            if(item==Press::rotate)rotate=true;
            else if(item==Press::open)(void)open();
            else if(item==Press::dialog){dialog->PointerMove(x,y);dialog->PointerUp();}
        }
        return true;
    }
    void draw(){
        if(!view || revision!=contentRevision)return;
        Canvas surface(view->ViewportSize());if(!(surface.s>0))return;
        view->Clear();
        auto label=[&](Box b,const std::string& text){
            const auto rect=surface.bounds(b);
            view->Text("system",text,rect,rect,1.f,surface.s);
        };
        if(showing){dialog->Draw(0.f);return;}
        if(fight())label(offer,"[ "+rules.command+" ]");
        else if(town)label(nextLeader,"[ "+rules.leaderButton+" ]");
        if(view->Pending())view->Render();
    }
};
}
