#include "adaptive_renderer.h"
#include "../../ui/rmlui/views/font_effects.h"
#include "../../ui/rmlui/views/layout_ownership.h"
#include "../../ui/rmlui/views/layout_sprite.h"
#include "../../ui/rmlui/views/viewport.h"
#include <RmlUi/Core/ComputedValues.h>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace pal4::rmlui;

void CheckRoleState(Rml::Context& context,const std::string& folder){
    auto* doc=context.LoadDocument(folder+"/CombatRoleState.rml");
    if(!doc)throw std::runtime_error("missing CombatRoleState layout");
    std::ifstream catalog(folder+"/../custom-fonts.txt");
    std::string labelFace="pal4-libian",statFace="pal4-system";
    for(std::string line;std::getline(catalog,line);){
        if(line.ends_with("\tpal4-lisu"))labelFace="pal4-lisu";
        if(line.ends_with("\tpal4-simhei"))statFace="pal4-simhei";
    }
    doc->SetProperty("pointer-events","none");
    doc->Show();
    const auto find=[&](const std::string& name){
        auto* e=doc->QuerySelector("[data-name="+name+"]");
        if(!e)throw std::runtime_error("missing "+name);
        return e;
    };
    for(auto [w,h]:{std::array{800,600},std::array{1280,800},std::array{1600,900},
                    std::array{1920,1080},std::array{2880,1620},std::array{3840,2160},
                    std::array{5120,2880},std::array{3440,1440},
                    std::array{5120,1440},std::array{1280,1024},std::array{720,720},
                    std::array{576,768},std::array{432,768},std::array{1129,635}}){
        const float scale=UiViewport(w,h).Scale(),width=w/scale,height=h/scale;
        context.SetDimensions({w,h});
        context.SetDensityIndependentPixelRatio(scale);
        for(const auto* control:{"Root","PanelRoleState","ImageFrame1","ImageFrame2","ImageFrame3"})
            for(const auto* axis:{"left","top","width","height"})
                detail::SetGeometryProperty(*find(control),axis,0.f);
        context.Update();
        const auto check=[&](const std::string& name,float x,float y,float sx,float sy){
            auto* e=find(name);
            const auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto extent=e->GetBox().GetSize(Rml::BoxArea::Border);
            if(std::abs(p.x-x*scale)>1 || std::abs(p.y-y*scale)>1 ||
               std::abs(extent.x-sx*scale)>1 || std::abs(extent.y-sy*scale)>1)
                throw std::runtime_error("bounds: "+name+" at "+std::to_string(w)+"x"+std::to_string(h));
            return e;
        };
        check("Root",0,0,width,height);
        check("PanelRoleState",0,height-145,width,145);
        auto* ornament=doc->QuerySelector(".combat-rail");
        if(!ornament)throw std::runtime_error("missing battle rail");
        Rml::ElementList rows;
        ornament->QuerySelectorAll(rows,".rail-row");
        const int railHeight=scale>=4.5f ? 264 : scale>=3.5f ? 200 : scale>=2.6f ? 157 :
                             scale>=1.8f ? 108 : scale>=1.15f ? 77 : 48;
        int visibleRows=0;
        for(auto* row:rows){
            if(!row->IsVisible(true))continue;
            ++visibleRows;
            if(!row->IsClassSet("rail-"+std::to_string(railHeight)+"px"))
                throw std::runtime_error("wrong battle rail density at "+std::to_string(w));
            float edge=0;
            int caps=0,tiles=0;
            for(int i=0;i<row->GetNumChildren();++i){
                auto* piece=row->GetChild(i);
                if(!piece->IsVisible(true))continue;
                const auto p=piece->GetAbsoluteOffset(),s=piece->GetBox().GetSize();
                if(std::abs(p.x-edge)>.6f || std::abs(p.y+s.y-h)>.6f || s.x<=0)
                    throw std::runtime_error("battle rail gap at "+std::to_string(w));
                if(piece->IsClassSet("rail-cap")){
                    ++caps;
                    if(std::abs(s.x-s.y*242.f/264.f)>1.f)
                        throw std::runtime_error("stretched battle rail cap at "+std::to_string(w));
                }else ++tiles;
                edge=p.x+s.x;
            }
            const auto count=std::lround((width*264.f/(92.f/1.8f)-2*242.f)/542.f);
            if(caps!=2 || tiles!=count || std::abs(edge-w)>.6f)
                throw std::runtime_error("battle rail repeat count at "+std::to_string(w));
        }
        if(!rows.empty() && visibleRows!=1)throw std::runtime_error("battle rail density selection");
        for(int count=1;count<=3;count++){
            for(int i=0;i<3;i++)
                find("ImageFrame"+std::to_string(i+1))->SetProperty("display",i<count?"block":"none");
            context.Update();
            for(int i=0;i<count;i++){
                const float fx=(width-207-(count-1)*228)*.5f+i*228;
                const auto slot=std::to_string(i+1);
                auto* frame=check("ImageFrame"+slot,fx,height-145,207,142);
                check("ImageHp"+slot,fx+130,height-99,72,4);
                check("ImageRole"+slot,fx,height-138,198,138);
                if(detail::LayoutSprite(*find("StaticRoleHp"+slot),"data-bitmap-48").empty())
                    throw std::runtime_error("missing HD meter glyph");
                const auto icon=detail::HudSprite(*find("ImgStatus"+slot+"0"),"pal4-ui:imagesets/kuang0.png?528,524,22,22,0");
                if(!icon.ends_with("kuang0-ding.tga"))throw std::runtime_error("wrong status icon binding");
                auto* swap=check("BtnSubstitution"+slot,fx+127,height-43,44,20);
                const auto center=swap->GetAbsoluteOffset()+swap->GetBox().GetSize()*.5f;
                context.ProcessMouseMove(int(center.x),int(center.y),0);
                context.Update();
                auto* caption=swap->QuerySelector(".content");
                if(!swap->IsPseudoClassSet("hover")||!caption||
                   caption->GetComputedValues().font_family()!=labelFace)
                    throw std::runtime_error("substitution hit or label");
                Rml::ElementList stats;
                frame->QuerySelectorAll(stats,".combat-stat");
                if(stats.size()!=3)throw std::runtime_error("missing combat meter captions");
                for(auto* stat:stats){
                    const auto& style=stat->GetComputedValues();
                    const auto* property=stat->GetProperty(Rml::PropertyId::FontEffect);
                    auto effects=property?property->Get<Rml::FontEffectsPtr>():nullptr;
                    if(style.font_family()!=statFace || style.font_weight()!=Rml::Style::FontWeight::Normal ||
                       style.transform() || !effects || effects->list.size()!=1 ||
                       !detail::ResolveRelativeOutline(*effects->list[0],int(style.font_size())))
                        throw std::runtime_error("incorrect combat meter font or relative outline");
                }
                auto* name=find("ImgName"+slot);
                const std::array classes={"tianhezi","menlizi","murongzi","lingshazi"};
                Rml::ElementList labels;
                name->QuerySelectorAll(labels,".combat-label");
                if(labels.size()!=classes.size())throw std::runtime_error("missing role names");
                for(std::size_t role=0;role<classes.size();++role){
                    const auto sprite="pal4-ui:imagesets/zi0.png?992,"+std::to_string(57*role)+",17,57,0";
                    name->SetAttribute("data-hud-image",detail::HudSpriteKey(sprite));
                    context.Update();
                    int shown=0;
                    for(auto* label:labels){
                        if(!label->IsVisible(true))continue;
                        ++shown;
                        const auto& style=label->GetComputedValues();
                        if(!label->IsClassSet(classes[role]) || style.font_family()!="pal4-libian" ||
                           style.font_weight()!=Rml::Style::FontWeight::Normal || style.transform())
                            throw std::runtime_error("wrong name or typeface after substitution");
                    }
                    if(shown!=1)throw std::runtime_error("expected one combat name");
                }
                const auto portrait=detail::HudSprite(*frame,"pal4-ui:imagesets/gy0.png?0,518,119,138,0");
                if(!portrait.ends_with("zhandoutianhe.tga")||
                   !detail::HudSprite(*frame,"pal4-ui:imagesets/zi0.png?0,518,119,138,0").empty())
                    throw std::runtime_error("wrong combat portrait binding");
            }
        }
    }
    context.UnloadDocument(doc);
    context.Update();
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    AdaptiveRenderer renderer;
    Rml::SystemInterface system;
    Rml::FontEngineInterface fonts;
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&renderer);
    Rml::SetFontEngineInterface(&fonts);
    if(!Rml::Initialise())return 2;
    auto outline=pal4::rmlui::detail::CreateRelativeOutlineInstancer();
    Rml::Factory::RegisterFontEffectInstancer("relative-outline",outline.get());
    int status=0;
    try{
        auto* context=Rml::CreateContext("adaptive-combat-state",{800,600});
        if(!context)throw std::runtime_error("cannot create context");
        CheckRoleState(*context,argv[1]);
        std::cout<<"CombatRoleState passed\n";
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        status=1;
    }
    Rml::Shutdown();
    return status;
}
