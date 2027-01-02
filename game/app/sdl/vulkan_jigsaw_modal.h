#pragma once
#include "pointer_viewport.h"
#include "puzzle_gamepad.h"

#include "core/session/jigsaw_puzzle.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <RmlUi/Core/Context.h>
#include <SDL.h>
#include <algorithm>
#include <array>
#include <memory>
#include <functional>
#include <stdexcept>
#include <string>

// Presentation only: all board transitions and the result wait belong to
// JigsawPuzzle. Source layout and atlas data come from the player's UI archive.
class VulkanJigsawModal final {
    using Model=pal4::portable::JigsawPuzzle;
public:
    VulkanJigsawModal(Rml::Context& context,std::string root,pal4::portable::UiReader reader,Model& model,std::function<std::string(int)> counter)
        :context_(context),model_(model),counter_(std::move(counter)),
         page_(pal4::rmlui::CreateControlPageView(context,root,reader,"jigsawWindow",{},pal4::rmlui::RootSizing::source_maximum)),
         overlay_(pal4::rmlui::CreateDrawOverlayView(context,std::move(root),std::move(reader),
                    [](const auto& draw){draw();})) {
        if(!counter_)throw std::invalid_argument("Jigsaw counter formatter missing");
        const std::weak_ptr<pal4::portable::DrawOverlayView> weak=overlay_;
        model_.BindAssets([weak](auto set,auto image){auto view=weak.lock();
            if(!view)throw std::logic_error("Jigsaw image provider retired");
            return view->ImageSize(set,image);});
        page_->SetInputBlocker("StaticBoard",true);
        page_->BindPointerRelease([this](const auto& event){
            if(Visible() && event.control=="StaticBoard"){
                const auto r=page_->Rectangle("StaticBoard");
                model_.Pointer({r[0],r[1]},{event.x,event.y});
            }
        });
        page_->BindInput([this](const auto& event){
            if(Visible() && event.kind==pal4::portable::ControlPointerEvent::Kind::activate && event.control=="BtnClose")model_.Close();
        });
    }
    ~VulkanJigsawModal(){page_->BindInput({});page_->BindPointerRelease({});model_.BindAssets({});}
    bool Visible()const noexcept{return model_.visible();}
    void Sync(){
        if(!Visible()) {if(page_->Presented()){page_->PointerCancel();page_->SetPresented(false);}resultElapsed_=0;padHints_=false;return;}
        if(!page_->Presented()){
            page_->SetPresented(true);
            page_->SetTextFormatting("StaticStep",2,2);
            page_->SetSize("StaticStep",{350.f,24.f});
        }
        auto label=counter_(model_.remaining());
        if(padHints_ && model_.phase()==Model::Phase::playing)
            label+=model_.Holding()?"    方向移动  确认或取消放下":"    方向选块  肩键切换  确认拿起";
        page_->SetText("StaticStep",label);
    }
    bool Gamepad(pal4::sdl_game::SemanticGamepadFrame& pad){
        const auto [dx,dy]=direction_.Sample(pad);
        if(!Visible())return false;
        if(dx || dy || pad.confirm.pressed || pad.cancel.pressed ||
           pad.previous_page.pressed || pad.next_page.pressed)padHints_=true;
        if(pad.cancel.pressed)model_.KeyUp(1);
        else if(pad.confirm.pressed)model_.Confirm();
        else if(pad.previous_page.pressed || pad.next_page.pressed)model_.CycleFocus(pad.next_page.pressed);
        else if(dx)model_.KeyUp(dx<0?203:205);
        else if(dy)model_.KeyUp(dy<0?200:208);
        pad={};
        return true;
    }
    void Key(std::uint32_t scan){if(Visible())model_.KeyUp(scan);}
    bool Input(const SDL_Event& event,SDL_Window* window){
        if(!Visible())return false;
        Sync();
        if(event.type==SDL_KEYUP){
            padHints_=false;
            switch(event.key.keysym.sym){case SDLK_ESCAPE:Key(1);break;case SDLK_RETURN:case SDLK_KP_ENTER:Key(28);break;
                case SDLK_UP:Key(200);break;case SDLK_DOWN:Key(208);break;case SDLK_LEFT:Key(203);break;case SDLK_RIGHT:Key(205);break;default:break;}
        }else if(event.type==SDL_MOUSEMOTION || event.type==SDL_MOUSEBUTTONDOWN || event.type==SDL_MOUSEBUTTONUP){
            if(event.type==SDL_MOUSEBUTTONDOWN)padHints_=false;
            const int x=event.type==SDL_MOUSEMOTION?event.motion.x:event.button.x;
            const int y=event.type==SDL_MOUSEMOTION?event.motion.y:event.button.y;
            int w{},h{};pal4::sdl_game::PointerSize(window,&w,&h);const float scale=std::min(w/800.f,h/600.f);
            if(scale>0){const float sx=(x-(w-800.f*scale)*.5f)/scale,sy=(y-(h-600.f*scale)*.5f)/scale;
                page_->PointerMove(sx,sy);
                if(event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_LEFT)page_->PointerDown();
                if(event.type==SDL_MOUSEBUTTONUP && event.button.button==SDL_BUTTON_LEFT)page_->PointerUp();}
        }else if(event.type==SDL_WINDOWEVENT && (event.window.event==SDL_WINDOWEVENT_FOCUS_LOST || event.window.event==SDL_WINDOWEVENT_LEAVE))page_->PointerCancel();
        return true;
    }
    void Draw(float elapsed){
        Sync();if(!Visible())return;
        page_->Draw(elapsed);
        if(model_.phase()==Model::Phase::playing)resultElapsed_=0;
        else resultElapsed_+=std::max(0.f,elapsed);
        const auto board=page_->Rectangle("StaticBoard");
        const auto dim=context_.GetDimensions();const float scale=std::min(dim.x/800.f,dim.y/600.f);
        const float ox=(dim.x-800.f*scale)*.5f,oy=(dim.y-600.f*scale)*.5f;
        const pal4::portable::OverlayRectangle clip{ox+board[0]*scale,oy+board[1]*scale,ox+(board[0]+board[2])*scale,oy+(board[1]+board[3])*scale};
        overlay_->Clear();
        try {
            model_.Draw({board[0],board[1]},[&](auto set,auto image,const pal4::UiFloatRect& r){
                overlay_->Image(set,image,{ox+r.left*scale,oy+r.top*scale,ox+r.right*scale,oy+r.bottom*scale},clip,1.f);
            });
            // Original JigsawResultOverlay: centered at (400,300), image
            // starts at scale 20 and shrinks at 60/s to 1; alpha fades 2..3s.
            if(model_.phase()==Model::Phase::won || model_.phase()==Model::Phase::exhausted){
                const auto name=model_.phase()==Model::Phase::won?"gamewin":"gamelose";
                const auto size=overlay_->ImageSize("zi0",name);
                const float zoom=std::max(1.f,20.f-60.f*resultElapsed_);
                const float alpha=std::clamp(3.f-resultElapsed_,0.f,1.f);
                const float hw=size[0]*zoom*.5f,hh=size[1]*zoom*.5f;
                overlay_->Image("zi0",name,{ox+(400-hw)*scale,oy+(300-hh)*scale,
                    ox+(400+hw)*scale,oy+(300+hh)*scale},
                    {0,0,float(dim.x),float(dim.y)},alpha);
            }
            overlay_->Render();overlay_->Clear();
        }catch(...){overlay_->Clear();throw;}
    }
private:
    Rml::Context& context_;Model& model_;std::function<std::string(int)> counter_;
    std::shared_ptr<pal4::portable::ControlPageView> page_;
    std::shared_ptr<pal4::portable::DrawOverlayView> overlay_;
    float resultElapsed_{};
    pal4::sdl_game::PuzzleDirection direction_;
    bool padHints_{};
};
