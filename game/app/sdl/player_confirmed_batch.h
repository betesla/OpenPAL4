#pragma once
#include "app/mods/p0_bridge.h"
#include "app/sdl/pointer_viewport.h"
#include "core/extensions/presentation/confirmed_batch.h"
#include "core/mods/presentation_files.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "app/sdl/frame_step_plan.h"
#include <SDL.h>
#include <functional>
#include <map>
#include <ostream>

namespace pal4::sdl_game {
class PlayerConfirmedBatch {
    using Options=mods::presentation_files::SkipPolicy;
    using Contact=std::pair<SDL_TouchID,SDL_FingerID>;
    using Rect=portable::OverlayRectangle;
    std::map<Contact,int> held_;
    std::function<std::shared_ptr<portable::DrawOverlayView>()> create_;
    std::shared_ptr<portable::DrawOverlayView> view_;
    std::ostream& log_;
    presentation::ConfirmedBatch batch_;
    Options config_;
    bool loaded_{},handled_{};
    std::uint64_t generation_{};
    unsigned count_{},confirmations_{};
    static constexpr Rect trigger{342,10,458,58},positive{260,301,387,357},negative{413,301,540,357};
    struct Surface {
        float w,h,s,left,top;
        explicit Surface(std::array<unsigned,2> a):w(float(a[0])),h(float(a[1])),s(std::min(w/800.f,h/600.f)),
            left((w-800*s)*.5f),top((h-600*s)*.5f){}
        Rect scale(Rect r)const{return {left+r[0]*s,top+r[1]*s,left+r[2]*s,top+r[3]*s};}
    };
    static bool hit(Rect r,float x,float y){return x>=r[0]&&x<r[2]&&y>=r[1]&&y<r[3];}
    void report(){
        log_<<"presentation batch finish steps="<<count_<<" confirms="<<confirmations_<<std::endl;
        count_=confirmations_=0;
    }
    void command(int id){
        handled_=true;
        if(id==1&&!owns()){batch_.request();log_<<"presentation batch prompt"<<std::endl;}
        else if(id==2&&batch_.prompt()){batch_.accept();log_<<"presentation batch start"<<std::endl;}
        else if(id==3)cancel();
    }
    void cancel(){
        if(batch_.running())report();
        else if(batch_.prompt())log_<<"presentation batch cancel"<<std::endl;
        batch_.cancel();
        for(auto& [token,id]:held_)id=0;
    }
public:
    PlayerConfirmedBatch(Rml::Context& context,const std::string& root,portable::UiReader reader,std::ostream& log):log_(log){
        create_=[&context,root,reader=std::move(reader)]{
            return rmlui::CreateDrawOverlayView(context,root,reader,[](const auto& draw){draw();},rmlui::BitmapSizing::explicit_scale);
        };
    }
    bool owns()const{return batch_.prompt()||batch_.running();}
    bool consumed()const{return owns()||handled_;}
    bool running()const{return batch_.running();}
    void reset(){cancel();batch_.sync(false,nullptr,nullptr);}
    bool installed()const noexcept{return bool(view_);}
    template<class Check>void sync(const Check& eligible,const void* script,const void* level){
        handled_=false;
        if(!loaded_||generation_!=mods::contentRevision){
            reset();
            view_.reset();
            config_={};
            if(auto doc=mods::GetContent(mods::presentation_files::skip)){
                config_=mods::presentation_files::ParseSkip(mods::presentation_files::Data::parse(doc->text));
                view_=create_();
            }
            loaded_=true;
            generation_=mods::contentRevision;
        }
        const bool was=running();
        batch_.sync(view_&&eligible(),script,level);
        if(was&&!running())report();
        if(!batch_.available())for(auto& [token,id]:held_)id=0;
    }
    // Let the existing hold router first resolve a short tap vs. a hold.
    bool tap(const SDL_Event& e){
        if(e.type!=SDL_KEYDOWN||e.key.repeat||!batch_.available()||owns()||handled_||
           (e.key.keysym.mod&(KMOD_CTRL|KMOD_ALT|KMOD_SHIFT|KMOD_GUI)))return false;
        if(config_.key!=SDL_GetKeyName(e.key.keysym.sym))return false;
        command(1);return true;
    }
    bool event(const SDL_Event& e,SDL_Window* window){
        if(!view_&&held_.empty())return false;
        if(e.type==SDL_APP_WILLENTERBACKGROUND||e.type==SDL_APP_DIDENTERBACKGROUND||
           (e.type==SDL_WINDOWEVENT&&(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST||e.window.event==SDL_WINDOWEVENT_MINIMIZED))){
            reset();held_.clear();return false;
        }
        if(owns()&&(e.type==SDL_KEYUP||e.type==SDL_KEYDOWN)){
            if(e.type==SDL_KEYDOWN&&!e.key.repeat){
                const auto key=e.key.keysym.sym;
                if(key==SDLK_ESCAPE||key==SDLK_n||config_.key==SDL_GetKeyName(key))command(3);
                else if(batch_.prompt()&&(key==SDLK_RETURN||key==SDLK_SPACE||key==SDLK_y||key==SDLK_KP_ENTER))command(2);
            }
            return true;
        }
        const bool finger=e.type==SDL_FINGERDOWN||e.type==SDL_FINGERUP||e.type==SDL_FINGERMOTION;
        const bool mouse=e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEBUTTONUP;
        if(!finger&&!mouse)return owns()&&(e.type==SDL_MOUSEMOTION||e.type==SDL_MOUSEWHEEL);
        if(mouse&&e.button.which==SDL_TOUCH_MOUSEID)return consumed()||!held_.empty();
        if(mouse&&e.button.button!=SDL_BUTTON_LEFT)return owns();
        const Contact key=finger?Contact{e.tfinger.touchId,e.tfinger.fingerId}:Contact{-1,-1};
        const auto old=held_.find(key);
        if(e.type==SDL_FINGERMOTION)return old!=held_.end()||owns();
        int width=0,height=0;
        PointerSize(window,&width,&height);
        const Surface s({unsigned(std::max(0,width)),unsigned(std::max(0,height))});
        int target=0;
        if(batch_.available()&&s.s>0){
            const float x=((finger?e.tfinger.x*s.w:float(e.button.x))-s.left)/s.s;
            const float y=((finger?e.tfinger.y*s.h:float(e.button.y))-s.top)/s.s;
            if(batch_.prompt())target=hit(positive,x,y)?2:hit(negative,x,y)?3:0;
            else if(hit(trigger,x,y))target=running()?3:1;
        }
        if(e.type==SDL_FINGERDOWN||e.type==SDL_MOUSEBUTTONDOWN){
            if(!target&&!owns())return false;
            held_[key]=target;return true;
        }
        if(old==held_.end())return owns();
        const bool activate=target&&target==old->second;
        held_.erase(old);
        if(activate)command(target);
        return true;
    }
    void pad(bool yes,bool no){
        if(owns()&&no)command(3);
        else if(batch_.prompt()&&yes)command(2);
    }
    void schedule(FrameStepPlan& plan,std::uint64_t ms){batch_.schedule(plan.count,plan.seconds,config_.steps,ms);}
    bool step(unsigned index,std::uint64_t now,bool ok,const void* script,const void* level){
        if(!running())return true;
        const auto go=batch_.step(index,now,ok,script,level);
        if(!running())report();
        if(go)++count_;
        return go;
    }
    void confirmed(){++confirmations_;}
    void draw(){
        if(!batch_.available()||!view_)return;
        Surface s(view_->ViewportSize());
        if(s.s<=0)return;
        view_->Clear();
        auto label=[&](Rect rect,const std::string& value,float factor){
            const auto box=s.scale(rect);
            const float text=s.s*factor,advance=view_->MeasureText("system",value,text);
            const float x=std::max(box[0],(box[0]+box[2]-advance)*.5f);
            const float y=std::max(box[1],(box[1]+box[3]-view_->FontLineSpacing("system")*text)*.5f);
            view_->Text("system",value,{x,y,box[2],box[3]},box,1.f,text);
        };
        if(batch_.prompt()){
            const auto bounds=s.scale({160,218,640,380});
            if(!config_.set.empty()){
                try{view_->Image(config_.set,config_.image,bounds,bounds,1.f);}
                catch(const std::exception& e){log_<<"presentation prompt background fallback: "<<e.what()<<std::endl;config_.set.clear();}
            }
            label({212,238,588,292},config_.message,1.28f);
            label(positive,config_.yes,1.3f);
            label(negative,config_.no,1.3f);
        }else label(trigger,running()?config_.stop:config_.button,1.18f);
        if(view_->Pending())view_->Render();
    }
};
}
