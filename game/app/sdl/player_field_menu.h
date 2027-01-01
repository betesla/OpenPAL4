#pragma once
#include "app/mods/p0_bridge.h"
#include "app/sdl/field_catalog.h"
#include "core/mods/frame_controls.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <SDL.h>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>

namespace pal4::sdl_game {
class PlayerFieldMenu {
    using Host=portable::ChapterHost;
    using Rect=portable::OverlayRectangle;
    using Contact=std::pair<SDL_TouchID,SDL_FingerID>;
    struct Surface {
        float scale,left,top;
        Surface(float w,float h):scale(std::min(w/800.f,h/600.f)),left((w-800*scale)/2),top((h-600*scale)/2){}
        Rect pixels(Rect b)const{return {left+b[0]*scale,top+b[1]*scale,left+b[2]*scale,top+b[3]*scale};}
    };
    std::shared_ptr<portable::DrawOverlayView> overlay_;
    std::function<std::shared_ptr<portable::DrawOverlayView>()> create_;
    std::uint64_t revision_{};
    bool available_{},menu_{},trade_{},full_{},empty_{};
    std::size_t selected_{},batchPage_{};
    mods::field::OfferBatch batch_;
    bool paging()const{return menu_ && batch_.count>1 && batchPage_<pages_.size();}
    std::vector<std::size_t> pages_;
    std::optional<std::pair<Contact,std::size_t>> down_;
    std::ostream& log_;
    static const auto& book(){return mods::field::current.catalog;}
    static bool visible(){return mods::controls::visible(mods::controls::Layer::Interface);}
    std::size_t count()const{return menu_?pages_.size()+(paging()?3:1):book().modes.size();}
    Rect bounds(std::size_t i)const{
        if(!menu_)return {18.f+124.f*i,65.f,134.f+124.f*i,104.f};
        if(i>pages_.size()){
            const float x=i==pages_.size()+1?226.f:405.f;
            return {x,460.f,x+169.f,507.f};
        }
        const float x=226.f+179.f*(i%2),y=123.f+55.f*(i/2);
        return {x,y,x+169.f,y+47.f};
    }
    void select(Host& h,std::size_t i){
        down_.reset();empty_=false;
        if(!menu_){
            if(!available_ || i>=book().modes.size() || !visible())return;
            full_=book().modes[i].full;
            batch_={};pages_.clear();
            for(std::size_t n=0;n<book().pages.size();++n)
                if(full_ || !book().pages[n].fullOnly)pages_.push_back(n);
            menu_=true;selected_=0;
            log_<<"field catalog open full="<<full_<<" pages="<<pages_.size()<<std::endl;
            return;
        }
        if(i==pages_.size()){close(h);return;}
        std::size_t request=0;
        if(i>pages_.size()){
            if(!paging() || i>pages_.size()+2)return;
            request=batch_.adjacent(i==pages_.size()+2);
            i=batchPage_;
        }
        batch_={};selected_=batchPage_=i;
        try{
            const auto& page=book().pages.at(pages_[i]);
            trade_=book().batches()?fielddb::OpenBatch(h,page,full_,batch_,request):fielddb::Open(h,page,full_);
        }
        catch(const std::exception& e){log_<<"field catalog open rejected: "<<e.what()<<std::endl;}
        empty_=!trade_;menu_=!trade_;if(empty_)batch_={};
    }
public:
    PlayerFieldMenu(Rml::Context& context,const std::string& root,portable::UiReader reader,std::ostream& log):log_(log){
        create_=[&context,root,reader=std::move(reader)]{
            return rmlui::CreateDrawOverlayView(context,root,reader,
                [](const auto& draw){draw();},rmlui::BitmapSizing::explicit_scale);
        };
    }
    ~PlayerFieldMenu(){mods::field::current={};++mods::field::epoch;}
    bool menu()const{return menu_;}
    bool active()const{return menu_ || trade_;}
    void close(Host& h){
        if(trade_ && h.trade.View().shop=="field/catalog")h.trade.Reset();
        if(active())log_<<"field catalog close"<<std::endl;
        available_=menu_=trade_=empty_=false;down_.reset();
    }
    void sync(Host& h){
        if(revision_==mods::contentRevision)return;
        close(h);revision_=mods::contentRevision;overlay_.reset();
        ++mods::field::epoch;mods::field::current={};
        try{
            auto next=mods::field::Mounted();
            if(!next.catalog.modes.empty())overlay_=create_();
            mods::field::current=std::move(next);
        }catch(const std::exception& e){log_<<"field services disabled: "<<e.what()<<std::endl;}
    }
    void update(Host& h,bool scene,bool free){
        if(!overlay_)return;
        if(!scene){close(h);return;}
        if(trade_ && !h.trade.View().list_visible){
            if(h.trade.View().visible && h.trade.View().shop=="field/catalog")h.trade.Reset();
            trade_=false;menu_=true;empty_=false;
        }
        available_=free && !h.trade.View().visible;
        if(menu_ && !available_)close(h);
    }
    // Native TradeOwner handles quantities, sales, confirmation and page changes.
    // Closing its list returns to this selector without completing any VM request.
    void reconcile(Host& h){
        if(trade_ && !h.trade.View().list_visible)update(h,true,true);
    }
    bool event(Host& h,SDL_Window* window,const SDL_Event& e){
        if(!overlay_ || trade_)return false;
        if((e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
           e.type==SDL_APP_WILLENTERBACKGROUND){down_.reset();return false;}
        if(!menu_ && !available_)return false;
        if(e.type==SDL_KEYDOWN && !e.key.repeat){
            const auto key=e.key.keysym.sym;
            if(!menu_){
                const auto mods=e.key.keysym.mod;
                if((mods&KMOD_CTRL)!=KMOD_CTRL || (mods&(KMOD_ALT|KMOD_GUI|KMOD_SHIFT)))return false;
                for(std::size_t i=0;i<book().modes.size();++i){
                    if(key==SDLK_0+static_cast<int>(book().modes[i].digit)){select(h,i);return true;}
                }
                return false;
            }
            if(key==SDLK_ESCAPE || key==SDLK_AC_BACK)close(h);
            else if(paging() && (key==SDLK_PAGEUP || key==SDLK_PAGEDOWN))
                select(h,pages_.size()+(key==SDLK_PAGEUP?1u:2u));
            else if(key==SDLK_RETURN || key==SDLK_SPACE)select(h,selected_);
            else if(key==SDLK_LEFT || key==SDLK_RIGHT || key==SDLK_UP || key==SDLK_DOWN){
                auto n=count();
                selected_=(selected_+n+(key==SDLK_LEFT?-1:key==SDLK_RIGHT?1:key==SDLK_UP?-2:2))%n;
            }
            return true;
        }
        if(menu_ && (e.type==SDL_KEYUP || e.type==SDL_KEYDOWN || e.type==SDL_MOUSEWHEEL ||
                     e.type==SDL_MOUSEMOTION || e.type==SDL_FINGERMOTION))return true;
        const bool finger=e.type==SDL_FINGERDOWN || e.type==SDL_FINGERUP;
        if(!finger && e.type!=SDL_MOUSEBUTTONDOWN && e.type!=SDL_MOUSEBUTTONUP)return false;
        if(!finger && e.button.which==SDL_TOUCH_MOUSEID)return menu_;
        if(!finger && e.button.button!=SDL_BUTTON_LEFT){
            if(menu_ && e.button.button==SDL_BUTTON_RIGHT && e.type==SDL_MOUSEBUTTONUP){close(h);return true;}
            return menu_;
        }
        const Contact id=finger?Contact{e.tfinger.touchId,e.tfinger.fingerId}:Contact{-1,0};
        int w{},height{};SDL_GetWindowSize(window,&w,&height);
        const Surface s{float(w),float(height)};
        const float x=finger?e.tfinger.x*w:float(e.button.x),y=finger?e.tfinger.y*height:float(e.button.y);
        std::size_t hit=count();
        if(visible() && s.scale>0)for(std::size_t i=0;i<count();++i){
            const auto b=s.pixels(bounds(i));
            if(x>=b[0] && x<b[2] && y>=b[1] && y<b[3]){hit=i;break;}
        }
        if(e.type==SDL_FINGERDOWN || e.type==SDL_MOUSEBUTTONDOWN){
            if(hit==count())return menu_;
            if(!down_)down_=std::make_pair(id,hit);
            return true;
        }
        if(!down_ || down_->first!=id)return menu_;
        const auto index=down_->second;
        down_.reset();
        if(hit==index)select(h,index);
        return true;
    }
    void draw(){
        if(!overlay_ || trade_ || (!menu_ && !available_) || !visible())return;
        auto size=overlay_->ViewportSize();
        const Surface s{float(size[0]),float(size[1])};
        if(s.scale<=0)return;
        overlay_->Clear();
        auto draw=[&](Rect area,const std::string& text,bool highlight){
            auto b=s.pixels(area);
            overlay_->Image("duihuakuang0",highlight?"bottonskill1":"bottonskill",b,b,1.f);
            const float width=overlay_->MeasureText("system",text,s.scale);
            const auto clip=b;
            b[0]=std::max(b[0],(b[0]+b[2]-width)*.5f);
            b[1]+=(area[3]-area[1]-20)*.5f*s.scale;
            overlay_->Text("system",text,b,clip,1.f,s.scale);
        };
        for(std::size_t i=0;i<count();++i){
            std::string label;
            if(!menu_)label=book().modes[i].title;
            else if(i<pages_.size()){
                label=book().pages[pages_[i]].title;
                if(paging() && i==batchPage_)label+=" "+std::to_string(batch_.index+1)+"/"+std::to_string(batch_.count);
            }else if(i==pages_.size())label=book().close;
            else label=i==pages_.size()+1?book().previousBatch:book().nextBatch;
            draw(bounds(i),label,(menu_ && selected_==i) || (down_ && down_->second==i));
        }
        if(menu_ && empty_)draw({236,463,566,503},book().empty,false);
        if(overlay_->Pending())overlay_->Render();
    }
};
} // namespace pal4::sdl_game
