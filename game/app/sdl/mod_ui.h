#pragma once
#include "core/mods/ui_system.h"
#include "app/sdl/mod_ui_feedback.h"
#include "presentation_pack.h"
#include "core/mods/scene_surface.h"
#include "core/mods/battle_port.h"
#include "app/sdl/director_shortcuts.h"
#include "app/mods/p0_bridge.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <memory>
namespace pal4::sdl_game {
void DrawSceneFx(Rml::Context&);
// No native events cross the guest boundary. One gesture has one owner until
// release, including across a visibility change. Never capture an unused key.
class ModUi final {
    using System=mods::ui::System;
    System system_,otherContext_;
    bool inDialogue_{},dialogueReady_{};
    std::shared_ptr<portable::DrawOverlayView> overlay_;
    mods::ui::Action action_;
    // Own transient state inside the existing callable. No global UI state
    // or changes to the layouts of ModUi, System, Panel or Control.
    PanelAction& actions(){return *action_.target<PanelAction>();}
    std::uint64_t revision_{};
    bool requested_{true},context_{},focus_{},drawn_{};
    struct Press {
        Uint32 release{};
        Sint64 device{},code{};
        bool operator==(const Press&) const=default;
    };
    Press held_;
    Press battlePress_;
    DirectorShortcuts shortcuts_;
    std::function<void()> sceneFx_;
    std::unique_ptr<PackLayers> layers_;
    int sceneSlot_{-1};
    std::uint64_t sceneSerial_{};
    int scenePick(float x,float y)const{
        const Viewport v(overlay_->ViewportSize());
        return v.scale>0 ? mods::surface::frame.pick((x*v.scale+v.left)/v.width,
            (y*v.scale+v.top)/v.height,v.width/v.height):-1;
    }
    void sceneActivate(int slot){
        const auto& frame=mods::surface::frame;
        if(frame.serial!=sceneSerial_ || slot!=sceneSlot_)return;
        for(const auto& p:system_.Panels())if(p.owner==frame.owner && p.scene==frame.key)
            for(const auto& c:p.controls)if(c.id==std::to_string(slot) && mods::ui::Label(p,c)){
                action_(p.owner,c.handler,c.value);return;
            }
    }
    enum class Mode {consume, pointer, confirm, shortcut, pan, scene, layer};
    Mode mode_{Mode::consume};
    std::string shortcut_;

    struct Viewport {
        float width,height,scale,left,top;
        explicit Viewport(std::array<unsigned,2> size):width(float(size[0])),height(float(size[1])),
            scale(std::min(width/800.f,height/600.f)),left((width-800*scale)*.5f),top((height-600*scale)*.5f){}
        portable::OverlayRectangle rect(float x,float y,float w,float h)const {
            return {left+x*scale,top+y*scale,left+(x+w)*scale,top+(y+h)*scale};
        }
    };
    static Press input(const SDL_Event& e){
        switch(e.type){
        case SDL_KEYDOWN:case SDL_KEYUP:return {SDL_KEYUP,0,e.key.keysym.sym};
        case SDL_CONTROLLERBUTTONDOWN:case SDL_CONTROLLERBUTTONUP:
            return {SDL_CONTROLLERBUTTONUP,e.cbutton.which,e.cbutton.button};
        case SDL_FINGERDOWN:case SDL_FINGERUP:return {SDL_FINGERUP,e.tfinger.touchId,e.tfinger.fingerId};
        case SDL_MOUSEBUTTONDOWN:case SDL_MOUSEBUTTONUP:
            if(e.button.button==SDL_BUTTON_LEFT && e.button.which!=SDL_TOUCH_MOUSEID)
                return {SDL_MOUSEBUTTONUP,e.button.which,e.button.button};
        }
        return {};
    }
    void cancel(){
        system_.Cancel();
        mode_=Mode::consume;
        shortcut_.clear();
        focus_=false;
    }
    void toggle(){
        cancel();
        requested_=!requested_;
        focus_=requested_;
        system_.SetVisible(requested_);
    }
public:
    ModUi(std::shared_ptr<portable::DrawOverlayView> view,mods::ui::Action action)
        :overlay_(std::move(view)),action_(PanelAction{std::move(action),{},{}}){}
    ModUi(Rml::Context& context,const std::string& root,portable::UiReader reader)
        :ModUi(rmlui::CreateDrawOverlayView(context,root,std::move(reader),
            [](const auto& draw){draw();},rmlui::BitmapSizing::explicit_scale),
            mods::ui::Action{}){sceneFx_=[&context]{DrawSceneFx(context);};layers_=MakePackLayers(context);}

    void PlaybackAvailable(bool visible){dialogueReady_=visible;}
    void Tick(bool context){
        bool dialogue=dialogueReady_;
        drawn_=false;
        if(revision_!=mods::contentRevision){
            cancel();
            system_=System{};otherContext_=System{};inDialogue_=false;
            actions().feedback.Reset();
            revision_=mods::contentRevision;
            try {
                std::map<std::string,std::pair<std::string,std::string>> declarations;
                for(auto& [key,file]:mods::SelectedContent("ui/panels/"))
                    declarations.emplace(key,std::pair{std::move(file.package),std::move(file.text)});
                auto meters=system_.LoadWithFeedback(declarations);
                // Only opt-in, non-modal controls may accompany a live page.
                // Use the same signed declarations and widget implementation
                // as exploration, without exposing unrelated shop/scene keys.
                decltype(declarations) playback;
                std::size_t index=0;
                for(auto& [key,source]:declarations){
                    const auto& panel=system_.Panels().at(index++);
                    if(key.starts_with("ui/panels/playback/") && !panel.modal && panel.scene.empty())
                        playback.emplace(key,std::move(source));
                }
                if(!playback.empty())otherContext_.Load(playback);
                actions().feedback.Reset(std::move(meters));
                requested_=true;
            }catch(const std::exception&){system_=System{};otherContext_=System{};}
        }
        if(dialogue && !inDialogue_ && otherContext_.Panels().empty())dialogue=false;
        if(dialogue!=inDialogue_){
            cancel();
            system_.SetVisible(false);
            std::swap(system_,otherContext_);
            inDialogue_=dialogue;
        }
        const bool layers=layers_ && layers_->tick(context && !dialogue && requested_);
        context_=(context || dialogue) && (layers || !system_.Panels().empty());
        if(!context_)cancel();
        system_.SetVisible(context_ && requested_);
    }
    bool Event(const SDL_Event& e,SDL_Window* window){
        int w=1,h=1;
        if(e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) SDL_GetWindowSize(window,&w,&h);
        return EventAt(e,w,h);
    }
    bool EventAt(const SDL_Event& e,int w,int h){
        auto* encounter=mods::battlePort;
        if((e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
           e.type==SDL_APP_WILLENTERBACKGROUND)actions().keys.Cancel();
        if(actions().keys.Route(e,system_,context_ && (!encounter || !encounter->visible()),action_))
            return true;
        if((e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
            e.type==SDL_APP_WILLENTERBACKGROUND ||
            (e.type==SDL_CONTROLLERDEVICEREMOVED && battlePress_.release==SDL_CONTROLLERBUTTONUP &&
             e.cdevice.which==battlePress_.device))battlePress_={};
        if(!encounter || !encounter->visible() || e.type==SDL_CONTROLLERDEVICEREMOVED ||
           e.type==SDL_APP_WILLENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST))shortcuts_.clear();
        const auto battleInput=input(e);
        if(battleInput.release && battlePress_==battleInput && e.type==battleInput.release){
            battlePress_={};return true;
        }
        if(encounter && encounter->visible()){
            using Key=mods::BattleInput;
            if(const auto* bindings=encounter->bindings();bindings && shortcuts_.route(*bindings,e,*encounter))return true;
            if(e.type==SDL_FINGERMOTION || e.type==SDL_MOUSEMOTION || e.type==SDL_MOUSEWHEEL ||
               e.type==SDL_CONTROLLERAXISMOTION)return true;
            if(e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP){
                if(e.button.button!=SDL_BUTTON_LEFT || e.button.which==SDL_TOUCH_MOUSEID)return true;
            }
            if(battleInput.release){
                if(e.type==battleInput.release || battlePress_.release || (e.type==SDL_KEYDOWN && e.key.repeat))return true;
                battlePress_=battleInput;
                if(e.type==SDL_FINGERDOWN || e.type==SDL_MOUSEBUTTONDOWN){
                    const Viewport v(overlay_->ViewportSize());
                    if(v.scale<=0 || w<=0 || h<=0)return true;
                    const float x=((e.type==SDL_FINGERDOWN?e.tfinger.x:float(e.button.x)/w)*v.width-v.left)/v.scale;
                    const float y=((e.type==SDL_FINGERDOWN?e.tfinger.y:float(e.button.y)/h)*v.height-v.top)/v.scale;
                    for(const auto& label:encounter->labels())if(label.button && x>=label.x && x<label.x+label.width &&
                        y>=label.y && y<label.y+label.height){encounter->input(label.input);break;}
                }else{
                    const auto key=e.type==SDL_KEYDOWN?e.key.keysym.sym:SDLK_UNKNOWN;
                    const int pad=e.type==SDL_CONTROLLERBUTTONDOWN?int(e.cbutton.button):-1;
                    if(key==SDLK_ESCAPE || pad==SDL_CONTROLLER_BUTTON_B)encounter->input(Key::Cancel);
                    else if(key==SDLK_SPACE || key==SDLK_RETURN || pad==SDL_CONTROLLER_BUTTON_A)encounter->input(Key::Confirm);
                    else if(key==SDLK_RIGHT || key==SDLK_TAB || pad==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)encounter->input(Key::Target);
                    else if(key==SDLK_UP || pad==SDL_CONTROLLER_BUTTON_DPAD_UP)encounter->input(Key::Skill);
                    else if(key==SDLK_LEFT || pad==SDL_CONTROLLER_BUTTON_DPAD_LEFT)encounter->input(Key::Command);
                    else if(key==SDLK_DOWN || pad==SDL_CONTROLLER_BUTTON_DPAD_DOWN)encounter->input(Key::Guard);
                    else if(key==SDLK_x || pad==SDL_CONTROLLER_BUTTON_X)encounter->input(Key::Swap);
                    else if(key==SDLK_f || pad==SDL_CONTROLLER_BUTTON_Y)encounter->input(Key::Escape);
                }
                return true;
            }
        }
        if((e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
            e.type==SDL_APP_WILLENTERBACKGROUND ||
            (e.type==SDL_CONTROLLERDEVICEREMOVED && held_.release==SDL_CONTROLLERBUTTONUP &&
             e.cdevice.which==held_.device)){
            cancel();held_={};return false;
        }
        if(mode_==Mode::pan && e.type==SDL_FINGERMOTION &&
           held_==Press{SDL_FINGERUP,e.tfinger.touchId,e.tfinger.fingerId}){
            auto& pan=mods::ui::scenePan;
            if(pan.active){
                pan.yaw=std::remainder(pan.yaw-e.tfinger.dx*3.1f,6.2831853f);
                pan.pitch=std::clamp(pan.pitch+e.tfinger.dy*1.9f,-1.18f,1.18f);
            }
            return true;
        }
        if(e.type==SDL_FINGERMOTION)return held_==Press{SDL_FINGERUP,e.tfinger.touchId,e.tfinger.fingerId};
        if(e.type==SDL_MOUSEMOTION)return held_.release==SDL_MOUSEBUTTONUP && held_.device==e.motion.which;
        auto press=input(e);
        if(!press.release)return false;
        const bool up=e.type==press.release;
        if(up && held_!=press)return false;
        if(!up && held_.release)return press==held_;
        if(!up && (!context_ || (e.type==SDL_KEYDOWN && e.key.repeat)))return false;
        const bool pointer=press.release==SDL_FINGERUP || press.release==SDL_MOUSEBUTTONUP;
        float x=-1,y=-1;
        if(pointer){
            Viewport v(overlay_->ViewportSize());
            if(v.scale>0 && w>0 && h>0){
                const bool touch=press.release==SDL_FINGERUP;
                x=((touch ? e.tfinger.x : float(e.button.x)/w)*v.width-v.left)/v.scale;
                y=((touch ? e.tfinger.y : float(e.button.y)/h)*v.height-v.top)/v.scale;
            }
        }
        if(up){
            held_={};
            if(system_.Visible()){
                if(mode_==Mode::layer && layers_)layers_->pointer(x,y,false,action_);
                if(mode_==Mode::scene)sceneActivate(scenePick(x,y));
                if(mode_==Mode::pointer)system_.Pointer(x,y,false,true,action_);
                if(mode_==Mode::confirm)system_.Activate(false,true,action_);
                if(mode_==Mode::shortcut)system_.Shortcut(shortcut_,false,true,action_);
            }
            mode_=Mode::consume;shortcut_.clear();return true;
        }
        auto capture=[&](Mode mode=Mode::consume){mode_=mode;held_=press;return true;};
        const auto key=e.type==SDL_KEYDOWN ? e.key.keysym.sym : SDLK_UNKNOWN;
        const int pad=e.type==SDL_CONTROLLERBUTTONDOWN ? int(e.cbutton.button) : -1;
        if(pad==SDL_CONTROLLER_BUTTON_LEFTSTICK || (pointer && x>=ToggleBounds[0] && x<ToggleBounds[0]+ToggleBounds[2] &&
            y>=ToggleBounds[1] && y<ToggleBounds[1]+ToggleBounds[3])){
            toggle();return capture();
        }
        if(key==SDLK_u && (e.key.keysym.mod&KMOD_CTRL)){
            if(!requested_)toggle();else focus_=!focus_;
            return capture();
        }
        const bool pan=!inDialogue_ && mods::ui::scenePan.active && e.type==SDL_FINGERDOWN;
        if(!system_.Visible())return pan && capture(Mode::pan);
        if(pointer){
            if(!inDialogue_ && layers_ && layers_->pointer(x,y,true,action_))return capture(Mode::layer);
            if(!system_.Pointer(x,y,true,false,action_)){
                if(!inDialogue_ && !mods::surface::frame.hits.empty() && (sceneSlot_=scenePick(x,y))>=0){
                    sceneSerial_=mods::surface::frame.serial;
                    return capture(Mode::scene);
                }
                return pan && capture(Mode::pan);
            }
            focus_=!inDialogue_;return capture(Mode::pointer);
        }
        const char* binding=key==SDLK_F6?"key:F6":key==SDLK_F7?"key:F7":
                            pad==SDL_CONTROLLER_BUTTON_X?"pad:X":pad==SDL_CONTROLLER_BUTTON_Y?"pad:Y":nullptr;
        if(binding && system_.Shortcut(binding,true,false,action_)){
            shortcut_=binding;return capture(Mode::shortcut);
        }
        if(!focus_)return false;
        if(key==SDLK_ESCAPE || pad==SDL_CONTROLLER_BUTTON_B){toggle();return capture();}
        if(key==SDLK_TAB || key==SDLK_DOWN || pad==SDL_CONTROLLER_BUTTON_DPAD_DOWN){
            system_.Navigate(1);return capture();
        }
        if(key==SDLK_UP || pad==SDL_CONTROLLER_BUTTON_DPAD_UP){system_.Navigate(-1);return capture();}
        if(key==SDLK_RETURN || key==SDLK_SPACE || pad==SDL_CONTROLLER_BUTTON_A){
            system_.Activate(true,false,action_);return capture(Mode::confirm);
        }
        return false;
    }
    // Snapshots inspect the same System that owns input, never another
    // interpretation of the packaged layout. A visible flag alone is not
    // evidence that the scene composition path actually drew this UI.
    const System& Panels()const noexcept{return system_;}
    bool HasFocus()const noexcept{return focus_;}
    bool Capturing()const noexcept{return held_.release!=0;}
    bool Drawn()const noexcept{return drawn_;}
    static constexpr std::array<float,4> ToggleBounds{680,8,118,40};
    void Draw(){
        if(auto* battle=mods::battlePort;battle && battle->visible()){
            const Viewport v(overlay_->ViewportSize());
            if(v.scale<=0)return;
            overlay_->Clear();
            for(const auto& label:battle->labels()){
                auto rect=v.rect(float(label.x),float(label.y),float(label.width),float(label.height));
                overlay_->Text("system",label.text,rect,rect,1.f,v.scale);
            }
            if(overlay_->Pending())overlay_->Render();
            return;
        }
        if(sceneFx_)sceneFx_();
        if(!context_)return;
        const Viewport v(overlay_->ViewportSize());
        if(v.scale<=0)return;
        overlay_->Clear();
        auto toggleBox=v.rect(ToggleBounds[0],ToggleBounds[1],ToggleBounds[2],ToggleBounds[3]);
        overlay_->Text("system",requested_?"[ MOD UI - ]":"[ MOD UI + ]",toggleBox,toggleBox,1.f,v.scale);
        int index=0;
        if(system_.Visible())for(const auto& panel:system_.Panels())for(const auto& c:panel.controls){
            const bool focused=index++==system_.Focus();
            const auto* text=mods::ui::Label(panel,c);
            if(!text)continue;
            auto label=panel.scene.empty()?std::string(focused?"> ":"  ")+*text:*text;
            auto bounds=v.rect(c.x,c.y,c.width,c.height);
            overlay_->Text("system",label,bounds,bounds,1.f,v.scale);
        }
        if(auto meter=actions().feedback.At(PanelAction::Now())){
            const float width=std::clamp(overlay_->MeasureText("system",meter->text,v.scale)/v.scale+8.f,40.f,640.f);
            const auto box=v.rect((800.f-width)*.5f,12.f,width,40.f);
            overlay_->Text("system",meter->text,box,box,meter->opacity,v.scale);
        }
        if(overlay_->Pending()){overlay_->Render();drawn_=true;}
    }
};
}
