#pragma once
#include "pointer_viewport.h"
#include "core/session/vulkan_sliding_puzzle.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/StringUtilities.h>
#include <SDL.h>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <string>

class VulkanHuarongModal final {
    using Model = pal4::portable::VulkanSlidingPuzzle;
    static constexpr int left=266, top=94, cell=67;
    static constexpr int ButtonX=573, ButtonY=500;
    enum class Press { none, tile, close };
    static bool OnClose(float x,float y) noexcept {
        return x>=ButtonX && x<ButtonX+90 && y>=ButtonY && y<ButtonY+40;
    }
    Model& model() noexcept {return model_;}
public:
    explicit VulkanHuarongModal(Rml::Context& context,Model& model):context_(context),model_(model){}
    ~VulkanHuarongModal(){ if(doc_)doc_->Close(); }
    bool Visible() const noexcept{return model_.visible();}
    void SyncClosed(){ if(!Visible()) {press_=Press::none;if(doc_){doc_->Close();doc_=nullptr;last_.clear();}} }
    bool Input(const SDL_Event& e,SDL_Window* win,std::ostream& trace){
        if(!Visible())return false;
        bool moved=false;
        auto& m=model();
        if(e.type==SDL_WINDOWEVENT && (e.window.event==SDL_WINDOWEVENT_FOCUS_LOST ||
           e.window.event==SDL_WINDOWEVENT_LEAVE || e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED)){
            press_=Press::none;
        }else if(e.type==SDL_KEYUP){
            switch(e.key.keysym.sym){
                case SDLK_ESCAPE:m.Escape();break;
                case SDLK_LEFT:moved=m.Move(-1,0);break;
                case SDLK_RIGHT:moved=m.Move(1,0);break;
                case SDLK_UP:moved=m.Move(0,-1);break;
                case SDLK_DOWN:moved=m.Move(0,1);break;
                default:break;
            }
        }else if(e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT){
            press_=Press::none;
            int width{},height{};pal4::sdl_game::PointerSize(win,&width,&height);
            const auto scale=std::min(float(width)/800.f,float(height)/600.f);
            if(scale>0.f){
                downX_=(e.button.x-(width-800.f*scale)*.5f)/scale;
                downY_=(e.button.y-(height-600.f*scale)*.5f)/scale;
                // An empty cell leaves keyboard selection intact, but owns no drag.
                if(OnClose(downX_,downY_))press_=Press::close;
                else if(downX_>=left && downY_>=top && downX_<left+4*cell && downY_<top+6*cell &&
                        m.Select(int(downX_-left)/cell,int(downY_-top)/cell))
                    press_=Press::tile;
            }
        }else if(e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_LEFT){
            int width{},height{};pal4::sdl_game::PointerSize(win,&width,&height);
            const auto scale=std::min(float(width)/800.f,float(height)/600.f);
            if(scale>0.f && press_!=Press::none){
                const auto x=(e.button.x-(width-800.f*scale)*.5f)/scale;
                const auto y=(e.button.y-(height-600.f*scale)*.5f)/scale;
                const float dx=x-downX_,dy=y-downY_;
                if(press_==Press::close){
                    if(!m.resultPending() && OnClose(x,y))m.Close();
                }else if(std::max(std::abs(dx),std::abs(dy))>=cell*.25f){
                    if(std::abs(dx)>std::abs(dy))moved=m.Move(dx>0?1:-1,0);
                    else moved=m.Move(0,dy>0?1:-1);
                }
            }
            press_=Press::none;
        }
        if(moved){
            for(const auto& tile:m.tiles())if(tile.id==m.selected()){
                trace<<"Vulkan puzzle moved tile="<<tile.id<<" x="<<tile.x<<" y="<<tile.y
                     <<" remaining="<<m.remaining()<<" solved="<<(m.phase()==Model::Phase::won)<<std::endl;
                break;
            }
        }
        return true;
    }
    void Draw(float dt){
        auto& m=model();
        m.Tick(dt);
        SyncClosed();
        if(!m.visible())return;
        if(!doc_){
            doc_=context_.LoadDocumentFromMemory(
              "<rml><head><title>Huarong</title></head><body id='board' style='width:100%;height:100%;margin:0;font-family:pal4-system;'></body></rml>");
            if(!doc_)throw std::runtime_error("Vulkan sliding puzzle window initialization failed");
            doc_->Show();
        }
        const auto dim=context_.GetDimensions();
        const float scale=std::min(dim.x/800.f,dim.y/600.f);
        const float ox=(dim.x-800.f*scale)*.5f, oy=(dim.y-600.f*scale)*.5f;
        std::ostringstream markup;
        auto box=[&](int x,int y,int w,int h,const char* color,const std::string& label,int size){
            markup<<"<div style='position:absolute;left:"<<ox+x*scale<<"px;top:"<<oy+y*scale
                <<"px;width:"<<w*scale<<"px;height:"<<h*scale<<"px;background-color:"<<color
                <<";color:#f2e4bd;text-align:center;line-height:"<<h*scale<<"px;font-size:"<<size*scale
                <<"px;border-radius:"<<3*scale<<"px;'>"<<label<<"</div>";
        };
        box(120,30,560,540,"#182d37f5","",12);
        box(190,46,420,36,"#233f49","移字机关",24);
        box(left,top,4*cell,6*cell,"#26383e","",12);
        box(left+cell,top+5*cell,2*cell,cell,"#305960","出口",18);
        for(const auto& t:m.tiles())box(left+t.x*cell+2,top+t.y*cell+2,t.w*cell-4,t.h*cell-4,
            m.selected()==t.id?"#b78032":t.id==7?"#84483b":"#43626a",
            Rml::StringUtilities::ToUTF8(static_cast<Rml::Character>(t.glyph)),28);
        box(555,114,110,48,"#233f49","剩余步数",17);
        box(555,162,110,50,"#233f49",std::to_string(m.remaining()),24);
        box(ButtonX,ButtonY,90,40,"#375763","关闭",17);
        if(m.resultPending())box(275,215,250,64,"#a06936",m.phase()==Model::Phase::won?"机关已解开":"步数已用尽",24);
        const auto next=markup.str();
        if(next!=last_){doc_->SetInnerRML(next);last_=next;}
        context_.Update();context_.Render();
    }
private:
    Rml::Context& context_;
    Model& model_;
    float downX_{},downY_{};
    Press press_{Press::none};
    Rml::ElementDocument* doc_{};
    std::string last_;
};
