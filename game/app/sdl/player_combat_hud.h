#pragma once
#include "app/mods/p0_bridge.h"
#include "core/mods/combat_hud.h"
#include "core/mods/frame_controls.h"
#include "render/vulkan/rmlui_combat_factory.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include <RmlUi/Core.h>
#include <cstdlib>
#include <ostream>

// This owner is downstream of the live battle; it neither advances actors nor
// acquires an input lease. No actor pointer is retained in the UI.
namespace pal4::sdl_game {
class PlayerCombatHud {
    Rml::Context& context_;
    std::ostream& log_;
    std::shared_ptr<portable::DrawOverlayView> overlay_;
    std::function<std::shared_ptr<portable::DrawOverlayView>()> makeView_;
    mods::hud::Layout layout_;
    std::uint64_t revision_{};
    bool release_{},failed_{},trace_{std::getenv("PAL4_TRACE_PRESENTATION")!=nullptr};
    std::string lastTrace_;
    using Rect=portable::OverlayRectangle;

    static void quad(Rml::Mesh& mesh,Rect box,Rml::ColourbPremultiplied tint){
        const int base=static_cast<int>(mesh.vertices.size());
        const auto [x,y,r,b]=box;
        for(auto point:std::array<Rml::Vector2f,4>{{{x,y},{r,y},{r,b},{x,b}}}){
            auto& v=mesh.vertices.emplace_back();
            v.position=point;v.colour=tint;v.tex_coord={0.f,0.f};
        }
        for(int i:{0,1,2,0,2,3})mesh.indices.push_back(base+i);
    }
    void actor(Rml::Mesh& mesh,const mods::hud::Panel& panel,const mods::hud::Subject& unit,
               int w,int h,float s){
        const auto origin=mods::hud::Position(panel,unit,w,h,s);
        auto box=[&](float x,float y,float width,float height)->Rect{
            const float l=origin.left+x*s,t=origin.top+y*s;
            return {l,t,l+width*s,t+height*s};
        };
        const Rect clip{0,0,float(w),float(h)};
        float y=0;
        for(const auto& row:panel.rows){
            const auto meter=unit.meter(row.field);
            quad(mesh,box(0,y+2,76,8),Rml::ColourbPremultiplied(83,239,255,255));
            quad(mesh,box(1,y+3,74,6),Rml::ColourbPremultiplied(0,0,0,255));
            if(meter.fraction()>0)
                overlay_->Image("gy0",row.track,box(2,y+4,std::max(1.f,72*meter.fraction()),4),clip,1.f);
            float x=79;
            for(const auto c:std::to_string(std::max(0,meter.value))){
                const std::string digit(1,c);
                const auto [gw,gh]=overlay_->ImageSize("font:Figures5",digit);
                const float fit=std::min(10.f/gw,11.f/gh);
                const float width=gw*fit,height=gh*fit;
                overlay_->Image("font:Figures5",digit,box(x,y+(11-height)*.5f,width,height),clip,1.f);
                x+=width;
            }
            y+=11;
        }
        for(std::size_t i=0;i<unit.icons.size();i++){
            const auto line=i/panel.columns;
            const auto count=std::min<std::size_t>(panel.columns,unit.icons.size()-line*panel.columns);
            const float x=origin.width/(2*s)-8.5f*count+17.f*(i%panel.columns);
            const float top=-18.f-17.f*line;
            overlay_->Image("kuang0",kStatusImages.at(unit.icons[i]-1),box(x,top,16,16),clip,1.f);
        }
    }
public:
    PlayerCombatHud(Rml::Context& context,const std::string& root,portable::UiReader reader,std::ostream& log)
        :context_(context),log_(log){
        makeView_=[&context,root,reader=std::move(reader)]{
            return rmlui::CreateDrawOverlayView(context,root,reader,
                [](const auto& draw){draw();},rmlui::BitmapSizing::explicit_scale);
        };
    }
    void sync(){
        if(revision_==mods::contentRevision)return;
        revision_=mods::contentRevision;
        release_=release_ || layout_.monsters.has_value();
        layout_={};
        overlay_.reset();
        lastTrace_.clear();
        failed_=false;
        try{
            layout_=mods::hud::Mounted();
            if(!layout_.empty())overlay_=makeView_();
        }catch(const std::exception& e){
            layout_={};
            log_<<"combat HUD unavailable: "<<e.what()<<std::endl;
        }
    }
    void draw(vulkan::RmlCombatFactory* factory,bool battle){
        if(!factory || !battle){lastTrace_.clear();return;}
        if(!release_ && (layout_.empty() || failed_))return;
        try{
            const auto size=context_.GetDimensions();
            if(release_){
                (void)factory->ObserveHud({},size.x,size.y);
                release_=false;
            }
            namespace ctl=pal4::mods::controls;
            if(!overlay_ || !ctl::visible(ctl::Layer::CombatValues) || size.x<=0 || size.y<=0)return;
            const ctl::Submission visible(true);
            const auto frame=factory->ObserveHud(layout_,size.x,size.y);
            struct Clear {portable::DrawOverlayView& view;~Clear(){view.Clear();}} clear{*overlay_};
            Rml::Mesh mesh;
            const float scale=std::min(size.x/800.f,size.y/600.f);
            std::string summary;
            auto show=[&](const auto& panel,const auto& units,const char* side){
                if(!panel)return;
                for(const auto& unit:units){
                    const bool shown=panel->overhead && unit.anchor.has_value();
                    if(shown)actor(mesh,*panel,unit,size.x,size.y,scale);
                    if(trace_){
                        summary+=" ";summary+=side;
                        summary+=std::to_string(unit.slot)+" bars="+std::to_string(shown)+
                            " icons="+std::to_string(unit.icons.size())+" inspect="+std::to_string(unit.inspected)+
                            " tooltip="+std::to_string(unit.inspected && panel->tooltip);
                        for(auto meter:unit.values)
                            summary+=" "+std::to_string(meter.value)+"/"+std::to_string(meter.limit);
                    }
                }
            };
            show(layout_.monsters,frame.monsters,"opponent");
            show(layout_.party,frame.party,"party");
            if(!mesh.vertices.empty()){
                auto& manager=context_.GetRenderManager();
                manager.PrepareRender(size);
                struct Reset{Rml::RenderManager& manager;~Reset(){manager.ResetState();}} reset{manager};
                auto geometry=manager.MakeGeometry(std::move(mesh));
                geometry.Render({});
            }
            if(overlay_->Pending())overlay_->Render();
            if(trace_ && summary!=lastTrace_){
                lastTrace_=summary;
                log_<<"combat HUD "<<size.x<<'x'<<size.y<<summary<<std::endl;
            }
        }catch(const std::exception& e){
            failed_=true;
            release_=layout_.monsters.has_value();
            layout_={};overlay_.reset();
            log_<<"combat HUD projection unavailable: "<<e.what()<<std::endl;
        }
    }
};
} // namespace pal4::sdl_game
