#include "../../ui/rmlui/views/viewport.h"
#include "../../ui/rmlui/views/font_effects.h"
#include "adaptive_renderer.h"
#include <RmlUi/Core/ComputedValues.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

struct Clicks final : Rml::EventListener {
    Rml::Element* last{};
    int count{};
    void ProcessEvent(Rml::Event& event) override {last=event.GetTargetElement();++count;}
};

enum class Page { title, savePoint, system };

void CheckViewport(Rml::Context& context,Rml::ElementDocument& doc,Clicks& clicks,Page page,int width,int height) {
    const pal4::rmlui::UiViewport viewport(width,height);
    const float scale=viewport.Scale();
    context.SetDimensions({width,height});
    context.SetDensityIndependentPixelRatio(scale);
    context.Update();
    auto control=[&](const std::string& name){
        auto* element=doc.QuerySelector("[data-name=\""+name+"\"]");
        if(!element || !element->IsVisible())throw std::runtime_error("missing control: "+name);
        return element;
    };
    auto check=[&](const std::string& name,float x,float y,float w,float h,bool click=false){
        auto* element=control(name);
        const auto p=element->GetAbsoluteOffset(Rml::BoxArea::Border);
        const auto size=element->GetBox().GetSize(Rml::BoxArea::Border);
        if(std::abs(p.x-x)>1 || std::abs(p.y-y)>1 ||
           std::abs(size.x-w*scale)>1 || std::abs(size.y-h*scale)>1)
            throw std::runtime_error("wrong rectangle: "+name+" at "+std::to_string(p.x)+","+std::to_string(p.y));
        if(!click)return;
        // Simulate the source-coordinate round trip used by the player. The
        // close target may be outside both axes of the legacy 800x600 sheet.
        const auto source=viewport.ToSource(x+w*scale/2,y+h*scale/2);
        const auto pixel=viewport.ToPixels(source[0],source[1]);
        context.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);
        context.Update();
        if(context.GetElementAtPoint({pixel[0],pixel[1]})!=element || !element->IsPseudoClassSet("hover"))
            throw std::runtime_error("missed hover: "+name);
        const int before=clicks.count;
        context.ProcessMouseButtonDown(0,0);
        context.Update();
        if(!element->IsPseudoClassSet("active"))throw std::runtime_error("missed press: "+name);
        context.ProcessMouseButtonUp(0,0);
        context.Update();
        if(clicks.count!=before+1 || clicks.last!=element)
            throw std::runtime_error("wrong click target: "+name);
    };
    // SystemSetting follows the upper gameplay sheet. Only the title dialog
    // is vertically centered, with the save-point popup 45dp from the top.
    const bool system=page==Page::system;
    const float left=width*.5f-(system?358:320)*scale;
    const float top=system?scale:page==Page::title?height*.5f-242*scale:45*scale;
    if(!system)check("Root",0,0,width/scale,height/scale);
    if(page==Page::savePoint) {
        check("dise",0,0,width/scale,height/scale);
        check("chucunyouxi",left+262*scale,top+2*scale,116,35);
        auto* heading=control("chucunyouxi");
        auto* label=heading->QuerySelector(".slot-list-heading");
        if(!label || heading->QuerySelector("img"))
            throw std::runtime_error("save-point heading must be live text");
        const auto& style=label->GetComputedValues();
        const auto* property=label->GetProperty(Rml::PropertyId::FontEffect);
        const auto effects=property?property->Get<Rml::FontEffectsPtr>():nullptr;
        if(style.font_family()!="pal4-libian" || style.font_weight()!=Rml::Style::FontWeight::Normal ||
           style.transform() || std::abs(style.font_size()-24*scale)>1 || !effects ||
           effects->list.size()!=3 || !pal4::rmlui::detail::ReplacesGlyphFill(*effects->list.back()))
            throw std::runtime_error("unexpected save-point title typography");
    }
    check("SaveWindow0",left,top,640,system?524:page==Page::title?551:520);
    check("List",left,top+36*scale,636,page==Page::title?394:393);
    check("SaveWindowzhong",left+scale,top+38*scale,639,388);
    Rml::ElementList tiles;
    control("SaveWindowzhong")->QuerySelectorAll(tiles,"img");
    if(tiles.size()!=4 || std::abs(tiles.front()->GetBox().GetSize(Rml::BoxArea::Border).y-106*scale)>1)
        throw std::runtime_error("save frame must tile at its source pitch");
    auto* list=control("List");
    if(!list->HasAttribute("data-card-kuang20-kuang21") ||
       (page!=Page::title && !list->HasAttribute("data-card-kuang20-kuang20")) ||
       !list->HasAttribute("data-card-kuang0-kuang21") || !list->HasAttribute("data-bar-bodyimage"))
        throw std::runtime_error("missing HD save-card or scrollbar graphics");
    check("SaveWindow1",left+scale,top+430*scale,669,94);
    constexpr std::array offsets{2,66,128,191,254,317,380,443,507,571};
    const auto maskName=system?"ImgDataMask":"ImgSelectMask";
    auto* mask=control(maskName);
    for(std::size_t i=0;i<offsets.size();++i){
        const auto name=(system?"BtnData":"BtnLoad")+std::to_string(i);
        auto* button=control(name);
        // Mirror SlotList::SetPage so the selected ornament is in the hit tree.
        button->AppendChild(mask->GetParentNode()->RemoveChild(mask));
        mask->SetProperty("left","-30dp");
        mask->SetProperty("top","-25dp");
        context.Update();
        const float x=left+(1+offsets[i])*scale;
        check(name,x,top+454*scale,64,51,true);
        check(maskName,x-(system?28:30)*scale,top+(system?430:429)*scale,119,88);
    }
    if(!system)check("BtnClose",width-46*scale,height-46*scale,40,40,true);
}
}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    AdaptiveRenderer renderer;
    Rml::SystemInterface system;
    Rml::FontEngineInterface fonts;
    Clicks clicks;
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&renderer);
    Rml::SetFontEngineInterface(&fonts);
    if(!Rml::Initialise())return 2;
    auto gradient=pal4::rmlui::detail::CreateVerticalGradientFontEffectInstancer();
    Rml::Factory::RegisterFontEffectInstancer("vertical-gradient",gradient.get());
    auto outline=pal4::rmlui::detail::CreateRelativeOutlineInstancer();
    Rml::Factory::RegisterFontEffectInstancer("relative-outline",outline.get());
    int status=0;
    try {
        auto* context=Rml::CreateContext("load",{800,600});
        if(!context)throw std::runtime_error("missing context");
        const auto layouts=std::filesystem::path(argv[1]).parent_path();
        for(auto page:{Page::title,Page::savePoint,Page::system}){
            const auto file=page==Page::title?std::filesystem::path(argv[1]):
                layouts/(page==Page::savePoint?"savewindow.rml":"SystemSetting.rml");
            auto* doc=context->LoadDocument(file.generic_string());
            if(!doc || !doc->QuerySelector(page==Page::title?".adaptive-load":".slot-panel"))
                throw std::runtime_error("missing adaptive storage page: "+file.string());
            if(page==Page::system){
                for(int i=0;i<3;++i){
                    auto* panel=doc->QuerySelector("[data-name=SettingWindow"+std::to_string(i)+"]");
                    if(!panel)throw std::runtime_error("missing system options panel");
                    panel->SetProperty("display","none");
                }
            }
            doc->AddEventListener("click",&clicks);
            doc->Show();
            for(auto [w,h]:{std::array{800,600},std::array{1024,768},std::array{1280,800},
                        std::array{1366,768},std::array{1600,900},std::array{1920,1080},
                        std::array{3840,2160},std::array{3440,1440},std::array{5120,1440},
                        std::array{1280,1024},std::array{720,720},std::array{576,768},
                        std::array{432,768},std::array{720,1280},std::array{800,600}}){
                CheckViewport(*context,*doc,clicks,page,w,h);
            }
            std::cout<<file.filename().string()<<" passed\n";
            doc->Close();
            context->Update();
        }
        std::cout<<clicks.count<<" click events verified\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";status=1;}
    Rml::Shutdown();
    return status;
}
