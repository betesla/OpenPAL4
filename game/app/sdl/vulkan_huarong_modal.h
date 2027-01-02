#pragma once
#include "ui/game/ui_i18n.h"
#include "pointer_viewport.h"
#include "puzzle_gamepad.h"
#include "core/session/vulkan_sliding_puzzle.h"
#include <RmlUi/Core/Context.h>
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <RmlUi/Core/StringUtilities.h>
#include <SDL.h>
#include <ostream>
#include <functional>
#include <memory>
#include <algorithm>
#include <cmath>
#include <string>

class VulkanHuarongModal final {
    using Model = pal4::portable::VulkanSlidingPuzzle;
    using Rect=pal4::portable::OverlayRectangle;
    static constexpr float cellWidth=67,cellHeight=68; // UiPropertyGrid::InitializePuzzleLayout
    enum class Press { none, tile, close };
    enum class Hint { none, focus, slide };
    void TraceMove(std::ostream& trace) const {
        for(const auto& tile:model_.tiles())if(tile.id==model_.selected()){
            trace<<"Vulkan puzzle moved tile="<<tile.id<<" x="<<tile.x<<" y="<<tile.y
                 <<" remaining="<<model_.remaining()<<" solved="<<(model_.phase()==Model::Phase::won)<<std::endl;
            break;
        }
    }
    static bool Contains(const Rect& r,float x,float y) noexcept {
        return x>=r[0] && y>=r[1] && x<r[0]+r[2] && y<r[1]+r[3];
    }
    void Present(){
        if(!page_->Presented()){
            page_->SetPresented(true);
            page_->SetTextFormatting("StaticText",2,2);
            page_->SetTextFormatting("StaticStep",2,2);
            page_->SetText("StaticText",text_(model_.titleTextId()));
            lastCount_=-1;
        }
        const auto hint=!padHints_ || model_.resultPending()?Hint::none:
            model_.selected()?Hint::slide:Hint::focus;
        if(lastCount_!=model_.remaining() || lastHint_!=hint){
            lastCount_=model_.remaining();
            if(lastHint_!=hint){
                // Use the space between the counter and close button, not the clue.
                page_->SetSize("StaticStep",{hint==Hint::none?110.f:320.f,26.f});
                lastHint_=hint;
            }
            std::string label=pal4::portable::i18n::Trf("puzzle.moves_left",{std::to_string(lastCount_)});
            if(hint==Hint::focus)label+="    方向选块  肩键切换  确认拿起";
            if(hint==Hint::slide)label+="    方向推动  确认或取消放下";
            page_->SetText("StaticStep",label);
            page_->SetTextColour("StaticStep",lastCount_<=10?0xffff0000u:0xffffffffu);
        }
    }
public:
    VulkanHuarongModal(Rml::Context& context,std::string root,pal4::portable::UiReader reader,
                       Model& model,std::function<std::string(unsigned)> text)
      :context_(context),model_(model),text_(std::move(text)),
       page_(pal4::rmlui::CreateControlPageView(context,root,reader,"puzzleWindow",{},pal4::rmlui::RootSizing::source_maximum)),
       overlay_(pal4::rmlui::CreateDrawOverlayView(context,std::move(root),std::move(reader),
                   [](const auto& draw){draw();},pal4::rmlui::BitmapSizing::explicit_scale)) {}
    bool Visible() const noexcept{return model_.visible();}
    void SyncClosed(){
        if(Visible())return;
        press_=Press::none;
        padHints_=false;
        resultElapsed_=0;
        if(page_->Presented()){page_->PointerCancel();page_->SetPresented(false);}
    }
    bool Gamepad(pal4::sdl_game::SemanticGamepadFrame& pad,std::ostream& trace){
        const auto [dx,dy]=direction_.Sample(pad);
        const bool step=dx || dy;
        if(!Visible())return false;
        if(press_==Press::none){
            if(step || pad.confirm.pressed || pad.cancel.pressed ||
               pad.previous_page.pressed || pad.next_page.pressed)padHints_=true;
            if(pad.cancel.pressed)model_.Escape();
            else if(pad.confirm.pressed)model_.Confirm();
            else if(pad.previous_page.pressed || pad.next_page.pressed)model_.CycleFocus(pad.next_page.pressed);
            else if(step && model_.Direction(dx,dy))TraceMove(trace);
        }
        pad={}; // Also consume the frame that closes the modal.
        return true;
    }
    bool Input(const SDL_Event& e,SDL_Window* win,std::ostream& trace){
        if(!Visible())return false;
        bool moved=false;
        Present();
        auto& m=model_;
        if(e.type==SDL_WINDOWEVENT && (e.window.event==SDL_WINDOWEVENT_FOCUS_LOST ||
           e.window.event==SDL_WINDOWEVENT_LEAVE || e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED)){
            page_->PointerCancel();
            press_=Press::none;
        }else if(e.type==SDL_KEYUP && press_==Press::none){
            padHints_=false;
            switch(e.key.keysym.sym){
                case SDLK_ESCAPE:m.Escape();break;
                case SDLK_RETURN:case SDLK_KP_ENTER:m.Confirm();break;
                case SDLK_PAGEUP:case SDLK_PAGEDOWN:m.CycleFocus(e.key.keysym.sym==SDLK_PAGEDOWN);break;
                case SDLK_LEFT:moved=m.Direction(-1,0);break;
                case SDLK_RIGHT:moved=m.Direction(1,0);break;
                case SDLK_UP:moved=m.Direction(0,-1);break;
                case SDLK_DOWN:moved=m.Direction(0,1);break;
                default:break;
            }
        }else if(e.type==SDL_MOUSEMOTION || ((e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEBUTTONUP) &&
                                            e.button.button==SDL_BUTTON_LEFT)){
            int width{},height{};pal4::sdl_game::PointerSize(win,&width,&height);
            const auto scale=std::min(float(width)/800.f,float(height)/600.f);
            if(scale<=0.f){page_->PointerCancel();press_=Press::none;return true;}
            const bool motion=e.type==SDL_MOUSEMOTION;
            const auto x=((motion?e.motion.x:e.button.x)-(width-800.f*scale)*.5f)/scale;
            const auto y=((motion?e.motion.y:e.button.y)-(height-600.f*scale)*.5f)/scale;
            page_->PointerMove(x,y);
            if(motion)return true;
            if(e.type==SDL_MOUSEBUTTONDOWN){
                padHints_=false;
                press_=Press::none;
                downX_=x;downY_=y;
                // An empty cell leaves keyboard selection intact, but owns no drag.
                const auto board=page_->Rectangle("StaticBoard");
                if(Contains(page_->Rectangle("BtnClose"),x,y)){
                    press_=Press::close;
                    page_->PointerDown();
                }
                else if(Contains(board,downX_,downY_) &&
                        m.Select(int((downX_-board[0])/cellWidth),int((downY_-board[1])/cellHeight)))
                    press_=Press::tile;
            }else if(press_!=Press::none){
                const float dx=x-downX_,dy=y-downY_;
                if(press_==Press::close){
                    page_->PointerUp();
                    if(!m.resultPending() && Contains(page_->Rectangle("BtnClose"),x,y))m.Close();
                }else if(std::max(std::abs(dx),std::abs(dy))>=cellWidth*.25f){
                    if(std::abs(dx)>std::abs(dy))moved=m.Move(dx>0?1:-1,0);
                    else moved=m.Move(0,dy>0?1:-1);
                }
                press_=Press::none;
            }
        }
        if(moved)TraceMove(trace);
        return true;
    }
    void Draw(float dt){
        model_.Tick(dt);
        SyncClosed();
        if(!Visible())return;
        Present();
        page_->Draw(dt);
        const auto board=page_->Rectangle("StaticBoard");
        const auto dim=context_.GetDimensions();
        const float scale=std::min(dim.x/800.f,dim.y/600.f);
        if(scale<=0)return;
        const float ox=(dim.x-800.f*scale)*.5f,oy=(dim.y-600.f*scale)*.5f;
        const Rect clip{ox+board[0]*scale,oy+board[1]*scale,
                        ox+(board[0]+board[2])*scale,oy+(board[1]+board[3])*scale};
        overlay_->Clear();
        struct Clear {pal4::portable::DrawOverlayView& view;~Clear(){view.Clear();}} clear{*overlay_};
        // The original board selects the sprite by extent, not by glyph or level.
        constexpr std::array names{"fangxiao","shu","heng","fang"};
        constexpr auto font="fontPuzzle";
        const auto line=overlay_->FontLineSpacing(font)*scale;
        for(const auto& t:model_.tiles()){
            const std::string image=names[(t.w>1?2:0)+(t.h>1?1:0)];
            const Rect r{clip[0]+t.x*cellWidth*scale,clip[1]+t.y*cellHeight*scale,
                         clip[0]+(t.x+t.w)*cellWidth*scale,clip[1]+(t.y+t.h)*cellHeight*scale};
            const bool selected=model_.selected()==t.id;
            overlay_->Image("youshang0",selected?image+"2":image,r,clip,1);
            if(!selected && model_.focus()==t.id)
                overlay_->Image("youshang0",image+"3",r,clip,1);
            const auto glyph=Rml::StringUtilities::ToUTF8(static_cast<Rml::Character>(t.glyph));
            const float width=overlay_->MeasureText(font,glyph,scale);
            const float x=(r[0]+r[2]-width)*.5f,y=(r[1]+r[3]-line)*.5f;
            overlay_->Text(font,glyph,{x,y,x+width,y+line},clip,1,scale);
        }
        if(model_.resultPending()){
            resultElapsed_+=std::max(0.f,dt);
            const auto name=model_.phase()==Model::Phase::won?"gamewin":"gamelose";
            const auto size=overlay_->ImageSize("zi0",name);
            const float zoom=std::max(1.f,20.f-60.f*resultElapsed_);
            const float hw=size[0]*zoom*.5f,hh=size[1]*zoom*.5f;
            overlay_->Image("zi0",name,{ox+(400-hw)*scale,oy+(300-hh)*scale,
                ox+(400+hw)*scale,oy+(300+hh)*scale},{0,0,float(dim.x),float(dim.y)},
                std::clamp(3.f-resultElapsed_,0.f,1.f));
        }
        overlay_->Render();
    }
private:
    Rml::Context& context_;
    Model& model_;
    std::function<std::string(unsigned)> text_;
    std::shared_ptr<pal4::portable::ControlPageView> page_;
    std::shared_ptr<pal4::portable::DrawOverlayView> overlay_;
    float downX_{},downY_{},resultElapsed_{};
    int lastCount_{-1};
    pal4::sdl_game::PuzzleDirection direction_;
    bool padHints_{};
    Hint lastHint_{Hint::none};
    Press press_{Press::none};
};
