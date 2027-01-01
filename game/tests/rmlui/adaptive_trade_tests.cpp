#include "adaptive_renderer.h"
#include "../../ui/rmlui/views/font_effects.h"
#include "../../ui/rmlui/views/viewport.h"
#include <RmlUi/Core/ComputedValues.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void CheckPage(Rml::Context& context,const std::string& path,const std::string& page) {
    const bool lisu=std::filesystem::exists(path+"/../fonts/pal4-lisu.ttf");
    auto* doc=context.LoadDocument(path+"/"+page+".rml");
    if(!doc)throw std::runtime_error("missing layout: "+page);
    doc->SetProperty("pointer-events","none");
    doc->Show();
    for(auto [w,h]:{std::array{800,600},std::array{1280,800},std::array{1600,900},
                    std::array{1920,1080},std::array{3840,2160},std::array{3440,1440},
                    std::array{5120,1440},std::array{1280,1024},std::array{720,720},
                    std::array{576,768},std::array{432,768},std::array{800,600}}){
        const float scale=pal4::rmlui::UiViewport(w,h).Scale();
        const float width=w/scale,height=h/scale,pad=(width-800)/2,extra=(height-600)/2;
        const auto dimensions=std::to_string(w)+"x"+std::to_string(h);
        context.SetDimensions({w,h});
        context.SetDensityIndependentPixelRatio(scale);
        context.Update();
        auto check=[&](const std::string& name,float x,float y,float sx,float sy,bool hit=false){
            auto* e=doc->QuerySelector("[data-name="+name+"]");
            if(!e)throw std::runtime_error("missing "+name);
            const auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto extent=e->GetBox().GetSize(Rml::BoxArea::Border);
            if(std::abs(p.x-x*scale)>1 || std::abs(p.y-y*scale)>1 ||
               std::abs(extent.x-sx*scale)>1 || std::abs(extent.y-sy*scale)>1)
                throw std::runtime_error("bounds: "+name+" at "+dimensions+" got "+
                    std::to_string(p.x/scale)+","+std::to_string(p.y/scale)+" "+
                    std::to_string(extent.x/scale)+"x"+std::to_string(extent.y/scale));
            if(hit){
                const auto center=p+extent*.5f;
                context.ProcessMouseMove(int(center.x),int(center.y),0);
                context.Update();
                auto* target=context.GetElementAtPoint(center);
                while(target && target!=e)target=target->GetParentNode();
                if(!target || !e->IsPseudoClassSet("hover"))
                    throw std::runtime_error("hit: "+name+" at "+dimensions);
            }
            return e;
        };
        if(page=="TradeSelectWindow"){
            check("FrameTradeSelector",width/2-70.5f,extra+118,141,291);
            check("BtnBuyEquip",width/2-63.5f,extra+120,129,28,true);
            check("BtnSellProp",width/2-63.5f,extra+201,129,29,true);
            check("BtnExit",width/2-63.5f,extra+310,129,28,true);
            continue;
        }
        check("Root",0,0,width,height);
        check("ditu",pad+21,315,321,131);
        check("dt2",pad+21,445,321,106);
        check("ditu3",pad+338,3,379,451);
        check("ditu6",pad+369,454,321,97);
        check("StaticNeedMoney",pad+572,472,68,20);
        check("StaticMoney",pad+572,514,68,20);
        auto* list=check("List",pad+379,38,304,404,true);
        Rml::ElementList headers;
        list->QuerySelectorAll(headers,".control-list-header");
        if(headers.size()!=5 || !list->HasAttribute("data-skin-sanjiaozuo3") ||
           !list->HasAttribute("data-skin-sanjiaoyou3"))
            throw std::runtime_error("missing list columns or quantity controls");
        check("BtnLeftArrow",pad+378,5,28,34,true);
        check("BtnRightArrow",pad+652,5,28,34,true);
        check("BtnHelp",width-46,9,38,36,true);
        check("BtnClose",width-46,height-44,40,40,true);
        check("ditu5",0,height-101,width,102);
        check("shang",70,0,width-68,3);
        check("youzhong",0,0,24,height-17);
        for(auto name:{"daoju","WindowRoleState"}){
            auto* side=check(name,width-108,0,108,height);
            auto* strip=side->QuerySelector(".trade-extension");
            if(!strip || std::abs(strip->GetBox().GetSize(Rml::BoxArea::Border).y-2*extra*scale)>1)
                throw std::runtime_error("right rail continuity: "+dimensions);
        }
        for(auto name:{"StaticBuy","StaticSell"}){
            auto* seal=check(name,pad+263,2,106,118);
            if(!seal->QuerySelector("span.trade-mode-caption"))
                throw std::runtime_error("missing live trade seal");
        }
        for(auto* button:{check("BtnOk",width/2-231.5f,height-41,151,33,true),
                          check("BtnCancel",width/2+80.5f,height-41,151,33,true)}){
            auto* label=button->QuerySelector(".content");
            if(!label || label->GetInnerRML().empty() ||
               label->GetComputedValues().font_family()!=(lisu?"pal4-lisu":"pal4-libian") ||
               label->GetComputedValues().font_weight()!=Rml::Style::FontWeight::Normal ||
               label->GetComputedValues().transform())
                throw std::runtime_error("expected unscaled live trade button");
        }
        Rml::ElementList stats;
        doc->QuerySelectorAll(stats,".trade-attribute-label, .trade-panel-level");
        if(stats.size()!=24)throw std::runtime_error("missing comparison labels");
    }
    doc->Close();
    context.Update();
    std::cout<<page<<" passed\n";
}
}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    AdaptiveRenderer renderer;
    Rml::SystemInterface system;
    Rml::FontEngineInterface fonts;
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&renderer);
    Rml::SetFontEngineInterface(&fonts);
    if(!Rml::Initialise())return 2;
    auto gradient=pal4::rmlui::detail::CreateVerticalGradientFontEffectInstancer();
    Rml::Factory::RegisterFontEffectInstancer("vertical-gradient",gradient.get());
    auto outline=pal4::rmlui::detail::CreateRelativeOutlineInstancer();
    Rml::Factory::RegisterFontEffectInstancer("relative-outline",outline.get());
    int status=0;
    try{
        auto* context=Rml::CreateContext("adaptive-trade",{800,600});
        if(!context)throw std::runtime_error("cannot create context");
        CheckPage(*context,argv[1],"TradeWindow");
        CheckPage(*context,argv[1],"TradeSelectWindow");
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        status=1;
    }
    Rml::Shutdown();
    return status;
}
