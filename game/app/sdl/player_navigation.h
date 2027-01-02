#pragma once
#include "ui/game/ui_i18n.h"
#include "app/mods/p0_bridge.h"
#include "app/sdl/ground_guidance.h"
#include "app/sdl/player_drive.h"
#include "app/sdl/player_read_reserve.h"
#include "app/sdl/waypoint_travel.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <RmlUi/Core.h>
#include <SDL.h>
#include <set>

namespace pal4::sdl_game {
class PlayerNavigation {
    using Host=portable::ChapterHost;
    using Rect=portable::OverlayRectangle;
    Host& h;
    Rml::Context& context;
    travel::Policy policy;
    WaypointTravel trip;
    GroundGuidance walk;
    PlayerDrive drive{h};
    PlayerReadReserve reserve;
    std::uint64_t revision=~std::uint64_t{},scene{},now{};
    std::function<std::shared_ptr<portable::DrawOverlayView>()> make;
    std::shared_ptr<portable::DrawOverlayView> view;
    bool ready{},shown{},portals{};
    struct Row {std::string text;int action;};
    std::vector<Row> rows;
    std::string title;
    std::size_t page{},cursor{};
    travel::Options menu;
    std::optional<travel::Decision> confirm;
    std::optional<std::array<float,2>> down;
    std::optional<int> pressed;
    std::set<SDL_Keycode> handled;
    enum { Previous=-1, Next=-2, Toggle=-3, Close=-4, Open=-5, Switch=-6, Accept=-7 };

    void close(){
        shown=false;pressed.reset();down.reset();confirm.reset();rows.clear();page=cursor=0;
    }
    void refresh(){
        rows.clear();
        if(confirm){
            const auto state=trip.scene();
            const auto& r=policy.routes[confirm->index];
            title=r.notice.empty()?r.entryNotice:r.notice;
            rows.push_back({!r.command.function.empty()?portable::i18n::Tr("nav.confirm"):policy.next(state,r)?portable::i18n::Tr("nav.confirm_warp"):portable::i18n::Tr("nav.confirm_fly"),Accept});
            rows.push_back({portable::i18n::Tr("nav.cancel"),Close});cursor=1;
            return;
        }
        title=portals?portable::i18n::Tr("nav.pick_entrance"):menu.rows.empty()?portable::i18n::Tr("nav.no_waypoint"):portable::i18n::Tr("nav.pick_waypoint");
        for(unsigned i=0;i<4 && page*4+i<menu.rows.size();++i){
            const auto index=menu.rows[page*4+i];
            rows.push_back({std::to_string(i+1)+". "+policy.routes[index].label,int(index)});
        }
        if(page)rows.push_back({portable::i18n::Tr("rml.common.prev_page"),Previous});
        if((page+1)*4<menu.rows.size())rows.push_back({portable::i18n::Tr("rml.common.next_page"),Next});
        if(portals || menu.portals)rows.push_back({portals?portable::i18n::Tr("nav.return_waypoint"):portable::i18n::Tr("nav.sub_entrance"),Toggle});
        rows.push_back({portable::i18n::Tr("feedback.close"),Close});
        cursor=rows.size()-1; // The original selection dialog defaults to Close.
        h.trace<<"navigation menu portals="<<portals<<" rows="<<menu.rows.size()<<" page="<<page<<std::endl;
    }
    void fire(int command){
        drive.allow(false,now);
        if(command==Close){close();return;}
        if(command==Switch){
            policy.click.enabled=!policy.click.enabled;
            walk.cancel();down.reset();
            h.trace<<"navigation input enabled="<<policy.click.enabled<<std::endl;
            return;
        }
        if(command==Previous || command==Next){if(command==Previous)--page;else ++page;refresh();return;}
        if(command==Open || command==Toggle){
            walk.cancel();down.reset();page=0;
            portals=command==Toggle && !portals;
            menu=policy.menu(trip.scene(),portals);
            shown=true;refresh();
            return;
        }
        if(command>=0){
            const auto s=trip.scene();
            const auto& r=policy.routes.at(command);
            if(travel::needsDecision(s,r)){
                if(!r.command.function.empty() && !s.local(r))throw std::runtime_error("trial no longer available");
                confirm=travel::Decision::capture(r,std::size_t(command),s,scene,revision,trip.timer());
                pressed.reset();down.reset();refresh();return;
            }
        }
        if(command==Accept && (!confirm || !confirm->presented))return;
        const auto target=command==Accept?confirm->index:std::size_t(command);
        const auto accepted=std::exchange(confirm,std::nullopt);
        close();ready=false;
        if(revision!=mods::contentRevision || scene!=h.scene_load_generation)
            throw std::runtime_error("navigation scene changed");
        if(accepted)trip.dispatch(target,now,accepted,revision);
        else trip.go(target,now);
    }
    static Rect bounds(int command,std::size_t row=0){
        if(command==Open)return {303,9,397,46};
        if(command==Switch)return {403,9,497,46};
        const auto y=113.f+52.f*row;
        return {127,y,673,y+46};
    }
    // No confirm button under any of the four route hit boxes:
    // a double tap selecting a route must not accept it.
    Rect rowBounds(std::size_t row)const{return bounds(0,row+(confirm?4:0));}
    static bool contains(const Rect& r,float x,float y){return x>=r[0] && y>=r[1] && x<r[2] && y<r[3];}
    std::optional<int> hit(float x,float y){
        if(!mods::controls::visible(mods::controls::Layer::Interface))return {};
        if(!shown){
            if(!policy.routes.empty() && contains(bounds(Open),x,y))return Open;
            if(policy.click.toggle && contains(bounds(Switch),x,y))return Switch;
        }else for(std::size_t i=0;i<rows.size();++i)if(contains(rowBounds(i),x,y)){
            cursor=i;return rows[i].action;
        }
        return {};
    }
    bool key(const SDL_KeyboardEvent& e){
        const auto k=e.keysym.sym;
        if(e.repeat)return shown || handled.contains(k);
        if(shown){
            if(k==SDLK_ESCAPE || k==SDLK_AC_BACK)close();
            else if(k==SDLK_UP)cursor=(cursor+rows.size()-1)%rows.size();
            else if(k==SDLK_DOWN)cursor=(cursor+1)%rows.size();
            else if(k==SDLK_RETURN || k==SDLK_SPACE || k==SDLK_KP_ENTER)fire(rows[cursor].action);
            else if(!confirm && k>=SDLK_1 && k<=SDLK_4 && std::size_t(k-SDLK_1)<rows.size() &&
                    rows[k-SDLK_1].action>=0)fire(rows[k-SDLK_1].action);
            else if(k==SDLK_LEFT && page && !confirm)fire(Previous);
            else if(k==SDLK_RIGHT && !confirm && (page+1)*4<menu.rows.size())fire(Next);
        }else{
            namespace ctl=mods::controls;
            auto chord=ctl::ParseChord(SDL_GetKeyName(k));
            if(!chord)return false;
            if(e.keysym.mod&KMOD_CTRL)chord->modifiers|=ctl::Ctrl;
            if(e.keysym.mod&KMOD_ALT)chord->modifiers|=ctl::Alt;
            if(e.keysym.mod&KMOD_SHIFT)chord->modifiers|=ctl::Shift;
            if(e.keysym.mod&KMOD_GUI)chord->modifiers|=ctl::Meta;
            if(chord==policy.open && ctl::visible(ctl::Layer::Interface))fire(Open);
            else if(chord==policy.click.toggle)fire(Switch);
            else return false;
        }
        handled.insert(k);
        return true;
    }
    void fail(const std::exception& e){
        h.trace<<"navigation cancelled: "<<e.what()<<std::endl;
        reset();
    }
public:
    PlayerNavigation(Host& host,Rml::Context& ctx,const std::string& root,portable::UiReader reader)
        :h(host),context(ctx),trip(host,policy),walk(host,policy.click){
        make=[&ctx,root,reader=std::move(reader)]{
            return rmlui::CreateDrawOverlayView(ctx,root,reader,
                [](const auto& draw){draw();},rmlui::BitmapSizing::explicit_scale);
        };
    }
    bool modal()const{return shown;}
    void reset(){
        close();trip.reset();walk.cancel();drive.allow(false,now);ready=false;handled.clear();
    }
    void sync(bool available,std::uint64_t time){
        now=time;reserve.sync(h.trace);
        try{
            if(revision!=mods::contentRevision){
                reset();revision=mods::contentRevision;view.reset();
                drive.mount();
                policy={};policy=travel::Mounted();
                if(policy.click.toggle || !policy.routes.empty()){
                    view=make();
                    h.trace<<"navigation loaded rows="<<policy.routes.size()<<" transits="<<policy.transits.size()
                           <<" click="<<policy.click.enabled<<std::endl;
                }
            }
            if(!view && !drive.installed())return;
            if(scene!=h.scene_load_generation){scene=h.scene_load_generation;close();walk.cancel();drive.cancel();}
            const bool free=available && h.arena && h.controller.Initialized() && h.controller.State().enabled &&
                h.controller.State().actor && h.players.Prepared() && h.game && !h.console.Active() &&
                (!h.game->Depth() || h.game->State()==portable::ScriptState::finished) &&
                !(h.chapter_jump && h.chapter_jump->InFlight()) &&
                !(h.camera_tracks && (h.camera_tracks->Playing() || h.camera_tracks->Waiting()));
            const bool waiting=trip.busy();
            trip.tick(free,time);
            ready=free && !waiting;
            if(shown && !mods::controls::visible(mods::controls::Layer::Interface))close();
            if(!ready){close();walk.cancel();}
            // An enabled point-to-move owns ground clicks. Toggling it off
            // returns them to steering; both can coexist with route menus.
            drive.allow(ready && !shown && !policy.click.enabled,time);
        }catch(const std::exception& e){fail(e);}
    }
    // Keyboard/modal input is processed before default bindings. Generated
    // touch pointers are already filtered by the virtual pad / pinch owners.
    bool event(const SDL_Event& e,int width,int height){
        if(drive.observe(e))return true;
        if(!view)return false;
        if(e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){
            close();walk.cancel();handled.clear();return false;
        }
        if(e.type==SDL_APP_WILLENTERBACKGROUND){close();walk.cancel();return false;}
        if(e.type==SDL_KEYUP)return handled.erase(e.key.keysym.sym)>0;
        if(!ready)return false;
        try{
            if(e.type==SDL_KEYDOWN)return key(e.key);
            const bool motion=e.type==SDL_MOUSEMOTION;
            const bool press=e.type==SDL_MOUSEBUTTONDOWN;
            if(!motion && !press && e.type!=SDL_MOUSEBUTTONUP)return false;
            if(!motion && e.button.button!=SDL_BUTTON_LEFT)return false;
            if(width<=0 || height<=0)return false;
            const auto x=float(motion?e.motion.x:e.button.x),y=float(motion?e.motion.y:e.button.y);
            const auto s=std::min(width/800.f,height/600.f);
            const auto target=hit((x-width*.5f)/s+400.f,(y-height*.5f)/s+300.f);
            if(motion){
                if(down && std::hypot((*down)[0]-x,(*down)[1]-y)>policy.click.slop)down.reset();
                return shown || pressed.has_value();
            }
            if(press){pressed=target;down.reset();return shown || pressed.has_value();}
            const auto captured=std::exchange(pressed,{});
            if(captured && target==captured)fire(*target);
            return shown || captured.has_value();
        }catch(const std::exception& ex){fail(ex);return true;}
    }
    bool point(const SDL_Event& event,int w,int hgt){
        if(!ready || shown || w<=0 || hgt<=0)return false;
        if(!policy.click.enabled)return drive.point(event,w,hgt);
        if((event.type!=SDL_MOUSEBUTTONDOWN && event.type!=SDL_MOUSEBUTTONUP) ||
           event.button.button!=SDL_BUTTON_LEFT)return false;
        const float x=float(event.button.x),y=float(event.button.y);
        if(event.type==SDL_MOUSEBUTTONDOWN){down=std::array{x,y};return true;}
        const auto start=std::exchange(down,{});
        if(!start || std::hypot((*start)[0]-x,(*start)[1]-y)>policy.click.slop)return false;
        try{walk.aim(x/w,y/hgt);}
        catch(const std::exception& e){fail(e);}
        return true;
    }
    void after(){walk.after();}
    void draw(){
        if(!ready || !view || !mods::controls::visible(mods::controls::Layer::Interface))return;
        try{
            const auto size=context.GetDimensions();
            const auto scale=std::min(size.x/800.f,size.y/600.f);
            if(scale<=0)return;
            view->Clear();
            Rml::Mesh mesh;
            auto label=[&](Rect box,const std::string& text,bool selected=false){
                for(unsigned i=0;i<4;++i)box[i]=i%2?(box[i]-300)*scale+size.y*.5f:(box[i]-400)*scale+size.x*.5f;
                const auto [l,t,r,b]=box;
                const int base=int(mesh.vertices.size());
                for(const auto point:std::array<Rml::Vector2f,4>{{{l,t},{r,t},{r,b},{l,b}}}){
                    auto& v=mesh.vertices.emplace_back();
                    v.position=point;v.tex_coord={0,0};
                    v.colour=selected?Rml::ColourbPremultiplied(45,106,109,243):Rml::ColourbPremultiplied(18,33,51,223);
                }
                for(int i:{0,1,2,0,2,3})mesh.indices.push_back(base+i);
                const auto width=view->MeasureText("system",text,scale);
                const auto zoom=width>0?std::min(1.f,(r-l-12*scale)/width):1.f;
                const auto x=(l+r-zoom*width)*.5f;
                view->Text("system",text,Rect{x,(t+b-20*scale*zoom)*.5f,r,b},box,1.f,scale*zoom);
            };
            if(shown){
                label({105,55,695,105},title);
                if(confirm){
                    const auto detail=confirm->effects(policy.routes[confirm->index].command);
                    if(!detail.empty())label({105,180,695,235},detail);
                }
                for(std::size_t i=0;i<rows.size();++i)label(rowBounds(i),rows[i].text,i==cursor);
            }else{
                if(!policy.routes.empty())label(bounds(Open),portable::i18n::Tr("nav.waypoint"));
                if(policy.click.toggle)label(bounds(Switch),policy.click.enabled?portable::i18n::Tr("nav.tap_move_on"):portable::i18n::Tr("nav.tap_move_off"),policy.click.enabled);
            }
            if(!mesh.vertices.empty()){
                auto& manager=context.GetRenderManager();
                manager.PrepareRender(size);
                struct Reset{Rml::RenderManager& manager;~Reset(){manager.ResetState();}} clear{manager};
                auto geometry=manager.MakeGeometry(std::move(mesh));
                geometry.Render({});
            }
            if(view->Pending()){
                view->Render();
                if(confirm)confirm->presented=true;
            }
        }catch(const std::exception& e){fail(e);}
    }
};
}
