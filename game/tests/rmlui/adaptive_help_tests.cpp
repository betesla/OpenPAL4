#include "../../ui/rmlui/views/font_effects.h"
#include "../../ui/rmlui/views/viewport.h"
#include "adaptive_renderer.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
Rml::Element& Control(Rml::ElementDocument& doc,const std::string& name){
    auto* e=doc.QuerySelector("[data-name=\""+name+"\"]");
    if(!e)throw std::runtime_error("missing help control "+name);
    return *e;
}

void CheckPage(Rml::Context& context,const std::filesystem::path& layouts,const std::string& name){
    auto* doc=context.LoadDocument((layouts/(name+".rml")).generic_string());
    if(!doc)throw std::runtime_error("unavailable page "+name);
    const bool help=name=="HelpWindow";
    if(help){
        // SceneHelp installs this blocker when entering the lower list.
        Control(*doc,"ImgDisusedMask").SetProperty("pointer-events","auto");
        for(auto* list:{"List1","List2"}){
            auto& e=Control(*doc,list);
            for(auto* attr:{"data-skin-olhoverrowimage","data-skin-olselectionbrushimage",
                            "data-skin-olxvertscrollbarbodyimage","data-skin-equipped"})
                if(!e.HasAttribute(attr))throw std::runtime_error(std::string(list)+" missing "+attr);
        }
        if(!Control(*doc,"EditInfo").HasAttribute("data-bar-bodyimage"))
            throw std::runtime_error("missing help scrollbar");
    }
    doc->Show();
    for(const auto [w,h]:{std::array{800,600},std::array{1600,900},std::array{1280,800},
                          std::array{1890,810},std::array{1128,635},std::array{576,768},
                          std::array{432,768},std::array{3840,2160},std::array{800,600}}){
        const pal4::rmlui::UiViewport vp(w,h);
        const float scale=vp.Scale();
        context.SetDimensions({w,h});
        context.SetDensityIndependentPixelRatio(scale);
        context.Update();
        // All offsets below are relative to the centre of the visible viewport.
        auto box=[&](const char* id,float x,float y,float width,float height){
            auto& e=Control(*doc,id);
            const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border);
            const auto size=e.GetBox().GetSize(Rml::BoxArea::Border);
            if(!e.IsVisible() || std::abs(p.x-(w*.5f+x*scale))>1 || std::abs(p.y-(h*.5f+y*scale))>1 ||
               std::abs(size.x-width*scale)>1 || std::abs(size.y-height*scale)>1)
                throw std::runtime_error(name+"/"+id+" incorrect bounds at "+std::to_string(w)+"x"+std::to_string(h));
        };
        if(help){
            box("WinHelpTips",-251.5f,-267,504,498);
            box("k11",47.5f,-25,205,228);
            box("List1",49.5f,-245,197,220);
            box("List2",49.5f,-21,197,220);
            box("EditInfo",-232.5f,-245,254,447);
            box("ImgDisusedMask",49.5f,-244,198,220);
            box("BtnClose",-15.5f,212,40,40);
            if(Control(*doc,"biaotouxiao").IsVisible())throw std::runtime_error("retired help label visible");
            if(context.GetElementAtPoint({w*.5f+110*scale,h*.5f-125*scale})!=&Control(*doc,"ImgDisusedMask"))
                throw std::runtime_error("help topic shield misses the upper list");
        }else{
            box("di",-w*.5f/scale,-h*.5f/scale,w/scale,h/scale);
            box("PanelInfo",-340.5f,-187.5f,681,375);
            box(name=="TutorialWindow"?"BtnOk":"quxiao",-78.5f,150.5f,151,33);
        }
        auto& button=Control(*doc,help?"BtnClose":name=="TutorialWindow"?"BtnOk":"quxiao");
        const auto p=button.GetAbsoluteOffset(Rml::BoxArea::Border)+button.GetBox().GetSize(Rml::BoxArea::Border)*.5f;
        const auto local=vp.ToSource(p.x,p.y);
        const auto pixel=vp.ToPixels(local[0],local[1]);
        context.ProcessMouseMove(int(pixel[0]),int(pixel[1]),0);
        context.ProcessMouseButtonDown(0,0);
        context.Update();
        if(!button.IsPseudoClassSet("active"))throw std::runtime_error(name+" button not clickable");
        context.ProcessMouseButtonUp(0,0);
        context.Update();
        if(button.IsPseudoClassSet("active"))throw std::runtime_error(name+" button stuck");
    }
    doc->Close();
    context.Update();
    std::cout<<name<<" passed\n";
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
    auto gradient=pal4::rmlui::detail::CreateVerticalGradientFontEffectInstancer();
    Rml::Factory::RegisterFontEffectInstancer("vertical-gradient",gradient.get());
    auto outline=pal4::rmlui::detail::CreateRelativeOutlineInstancer();
    Rml::Factory::RegisterFontEffectInstancer("relative-outline",outline.get());
    int status=0;
    try{
        auto* context=Rml::CreateContext("adaptive-help",{800,600});
        if(!context)throw std::runtime_error("cannot create context");
        for(auto* page:{"HelpWindow","TutorialWindow","xinshoujiaoxue"})CheckPage(*context,argv[1],page);
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        status=1;
    }
    Rml::Shutdown();
    return status;
}
