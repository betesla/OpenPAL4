#pragma once
#include "app/mods/p0_bridge.h"
#include "core/mods/frame_controls.h"
#include "core/mods/camera_presentation.h"
#include "core/extensions/presentation/still_capture.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "app/sdl/frame_step_plan.h"
#include <SDL.h>
#include <functional>
#include <map>
#include <ostream>
#include <set>

namespace pal4::sdl_game {
class PlayerFrameControls {
    using Gates=mods::controls::Gates;
    Gates gates_;
    std::vector<mods::controls::Shot> shots_;
    std::uint64_t revision_{};
    std::set<SDL_Keycode> keys_;
    std::map<std::pair<SDL_TouchID,SDL_FingerID>,std::optional<std::size_t>> contacts_;
    std::ostream& log_;
    std::shared_ptr<portable::DrawOverlayView> overlay_;
    std::function<std::shared_ptr<portable::DrawOverlayView>()> createOverlay_;
    bool enabled_{},reportedHold_{};
    struct Surface {
        float w,h,scale,left,top;
        explicit Surface(std::array<unsigned,2> v):w(float(v[0])),h(float(v[1])),
            scale(std::min(w/800.f,h/600.f)),left((w-800*scale)/2),top((h-600*scale)/2){}
    };
    void publish() const noexcept {mods::controls::mask=enabled_?gates_.hidden():0;}
    void fire(std::size_t i){
        const auto& rule=gates_.rule(i);
        if(rule.effect==mods::controls::Effect::Capture){
            if(shots_.size()<8)shots_.push_back(rule.shot);
            else log_<<"presentation capture queue full"<<std::endl;
            return;
        }
        gates_.trigger(i);publish();
        log_<<"presentation control "<<gates_.rule(i).name()<<" hidden="<<gates_.hidden()
            <<" paused="<<gates_.paused()<<std::endl;
    }
public:
    PlayerFrameControls(Rml::Context& context,const std::string& root,portable::UiReader reader,std::ostream& log)
        :log_(log){
#if defined(__ANDROID__) || defined(PAL4_IOS)
        createOverlay_=[&context,root,reader=std::move(reader)]{
            return rmlui::CreateDrawOverlayView(context,root,reader,
                [](const auto& draw){draw();},rmlui::BitmapSizing::explicit_scale);
        };
#else
        (void)context;(void)root;(void)reader;
#endif
    }
    ~PlayerFrameControls(){mods::controls::mask=0;}
    void reset() noexcept {
        shots_.clear();
        enabled_=reportedHold_=false;
        gates_.clear();
        for(auto& [_,id]:contacts_)id.reset();
        publish();
    }
    void sync(bool available){
        if(revision_!=mods::contentRevision){
            reset();
            revision_=mods::contentRevision;
            gates_=Gates{};
            overlay_.reset();
            try{
                auto next=mods::controls::Mounted();
                if(next.size() && createOverlay_)overlay_=createOverlay_();
                gates_=std::move(next);
            }
            catch(const std::exception& e){log_<<"presentation controls unavailable: "<<e.what()<<std::endl;}
        }
        enabled_=available && gates_.size()!=0;
        if(!enabled_)shots_.clear();
        if(!enabled_)for(auto& [_,id]:contacts_)id.reset();
        publish();
    }
    bool paused() const noexcept {return enabled_ && gates_.paused();}
    bool capturePending() const noexcept {return !shots_.empty();}
    bool cleanPending() const noexcept {for(const auto& shot:shots_)if(shot.cleanScene)return true;return false;}
    void capture(const auto& presenter,const std::filesystem::path& root,bool cleanSceneFrame=false){
        if(shots_.empty())return;
        auto shots=std::move(shots_);
        shots_.clear();
        if(revision_!=mods::contentRevision)return;
        const auto now=std::time(nullptr);
        for(auto shot:shots)try{
            if(shot.cleanScene && !cleanSceneFrame)throw std::runtime_error("clean scene frame unavailable");
            auto bytes=shot.cleanScene?presenter.CleanCaptureRgba():presenter.CaptureRgba();
            for(std::size_t i=3;i<bytes.size();i+=4)bytes[i]=255;
            const auto size=shot.cleanScene?presenter.CleanCaptureSize():std::array{int(presenter.RenderWidth()),int(presenter.RenderHeight())};
            const presentation::still::Image image{size[0],size[1],bytes};
            const auto path=presentation::still::Save(root,image,shot,now,log_);
            log_<<"presentation captured snapshoot/"<<path.filename().string()<<std::endl;
        }catch(const std::exception& e){log_<<"presentation capture failed: "<<e.what()<<std::endl;}
        catch(...){log_<<"presentation capture unavailable"<<std::endl;}
    }
    bool event(const SDL_Event& e){
        namespace ctl=mods::controls;
        if(e.type==SDL_APP_WILLENTERBACKGROUND ||
           (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
            shots_.clear();keys_.clear();contacts_.clear();return false;
        }
        if(e.type==SDL_KEYUP)return keys_.erase(e.key.keysym.sym)!=0;
        if(e.type==SDL_KEYDOWN){
            const auto key=e.key.keysym.sym;
            if(keys_.contains(key))return true;
            if(!enabled_)return false;
            auto chord=ctl::ParseChord(SDL_GetKeyName(key));
            if(!chord)return false;
            const auto mods=e.key.keysym.mod;
            if(mods&KMOD_CTRL)chord->modifiers|=ctl::Ctrl;
            if(mods&KMOD_ALT)chord->modifiers|=ctl::Alt;
            if(mods&KMOD_SHIFT)chord->modifiers|=ctl::Shift;
            if(mods&KMOD_GUI)chord->modifiers|=ctl::Meta;
            auto i=gates_.lookup(*chord);
            if(!i || (gates_.rule(*i).cameraActive && !mods::camera_presentation::active))return false;
            if(!e.key.repeat){keys_.insert(key);fire(*i);}
            return true;
        }
        if(!overlay_ || (e.type!=SDL_FINGERDOWN && e.type!=SDL_FINGERUP && e.type!=SDL_FINGERMOTION))return false;
        const auto token=std::pair{e.tfinger.touchId,e.tfinger.fingerId};
        if(e.type==SDL_FINGERMOTION)return contacts_.contains(token);
        const Surface s(overlay_->ViewportSize());
        auto id=enabled_ && s.scale>0 ? gates_.hit((e.tfinger.x*s.w-s.left)/s.scale,
                                                       (e.tfinger.y*s.h-s.top)/s.scale) : std::optional<std::size_t>{};
        if(id && gates_.rule(*id).cameraActive && !mods::camera_presentation::active)id.reset();
        if(e.type==SDL_FINGERDOWN){
            if(!id)return false;
            contacts_[token]=id;
            return true;
        }
        auto capture=contacts_.find(token);
        if(capture==contacts_.end())return false;
        const bool same=id && capture->second==id;
        contacts_.erase(capture);
        if(same)fire(*id);
        return true;
    }
    void adjust(FrameStepPlan& plan,bool scene){
        if(!enabled_ || !scene)return;
        using Mode=mods::controls::Plan::Mode;
        switch(gates_.next(plan.count>0).mode){
        case Mode::Normal:reportedHold_=false;return;
        case Mode::Hold:
            plan={0,0.f};
            if(!reportedHold_)log_<<"presentation simulation hold"<<std::endl;
            reportedHold_=true;
            return;
        case Mode::One:
            plan={1,presentation::ClockLease::Current().stepMs/1000.f};
            log_<<"presentation simulation single seconds="<<plan.seconds<<std::endl;
            reportedHold_=false;
        }
    }
    void draw(){
        if(!enabled_ || !overlay_ || gates_.hidden())return;
        const Surface s(overlay_->ViewportSize());
        if(s.scale<=0)return;
        overlay_->Clear();
        for(std::size_t i=0;i<gates_.size();++i){
            const auto& item=gates_.rule(i);
            if(!item.touch || (item.cameraActive && !mods::camera_presentation::active))continue;
            const auto& b=*item.touch;
            const portable::OverlayRectangle rect{s.left+b.x*s.scale,s.top+b.y*s.scale,
                s.left+(b.x+b.w)*s.scale,s.top+(b.y+b.h)*s.scale};
            const auto text=gates_.active(i)?"> "+b.label:b.label;
            overlay_->Text("system",text,rect,rect,1.f,s.scale);
        }
        if(overlay_->Pending())overlay_->Render();
    }
};
} // namespace pal4::sdl_game
