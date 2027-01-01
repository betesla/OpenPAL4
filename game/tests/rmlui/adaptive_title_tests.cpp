#include "../../ui/rmlui/views/font_effects.h"
#include "../../ui/rmlui/views/viewport.h"
#include "adaptive_renderer.h"
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Transform.h>
#include <iostream>
#include <cmath>
#include <array>
#include <algorithm>
#include <stdexcept>


int main(int argc, char** argv) {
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
    int status=0;
    try {
        auto* context=Rml::CreateContext("title",{800,600});
        auto* doc=context->LoadDocument(argv[1]);
        if(!doc || !doc->QuerySelector(".adaptive-title"))throw std::runtime_error("missing adaptive title");
        doc->Show();
        auto* settings=doc->QuerySelector(".settings-label");
        auto* picture=doc->QuerySelector(".picture-label");
        if(!settings || !picture)throw std::runtime_error("missing switchable labels");
        for(bool mode:{true,false}){
            doc->SetClass("settings-mode",mode);
            context->Update();
            if(settings->IsVisible()!=mode || picture->IsVisible()==mode)
                throw std::runtime_error("settings label toggle");
        }
        for(auto [width,height]:{std::array{1024,768},std::array{1280,800},std::array{1366,768},
            std::array{1600,900},std::array{1920,1080},std::array{3840,2160},std::array{2520,1680},std::array{3440,1440},std::array{5120,1440},
            std::array{1280,1024},std::array{720,1280},std::array{800,600}}) {
            const float scale=pal4::rmlui::UiViewport(width,height).Scale();
            context->SetDimensions({width,height});
            context->SetDensityIndependentPixelRatio(scale);
            context->Update();
            for(auto name:{"BtnNewGame","BtnLoadGame","BtnExit","BtnMovie","BtnInfomation","BtnAboutPal","BtnQuest","BtnPicture","logo"}) {
                auto* e=doc->QuerySelector(Rml::String("[data-name=\"")+name+"\"]");
                if(!e)throw std::runtime_error(name);
                auto p=e->GetAbsoluteOffset(Rml::BoxArea::Border);
                auto size=e->GetBox().GetSize(Rml::BoxArea::Border);
                auto center=p+size*0.5f;
                if(p.x < -1 || p.y < -1 || p.x+size.x>width+1 || p.y+size.y>height+1)
                    throw std::runtime_error(Rml::String("out of bounds: ")+name);
                if(e->GetTagName()=="button"){
                    context->ProcessMouseMove(int(center.x),int(center.y),0);
                    context->Update();
                    if(context->GetElementAtPoint(center)!=e || !e->IsPseudoClassSet("hover"))
                        throw std::runtime_error(Rml::String("miss: ")+name);
                    auto* label=e->QuerySelector(".content");
                    auto check_effects=[label,scale]{
                        const auto* prop=label ? label->GetProperty(Rml::PropertyId::FontEffect) : nullptr;
                        auto effects=prop ? prop->Get<Rml::FontEffectsPtr>() : nullptr;
                        if(!effects || effects->list.size()!=3 ||
                           !pal4::rmlui::detail::ReplacesGlyphFill(*effects->list[2]))
                            throw std::runtime_error("expected glow, outline and gradient");
                        const auto& style=label->GetComputedValues();
                        if(style.font_weight()!=Rml::Style::FontWeight::Normal)
                            throw std::runtime_error("menu label weight changed");
                        if(const auto transform=style.transform())
                            for(const auto& op:transform->GetPrimitives())
                                if(op.type!=Rml::TransformPrimitive::TRANSLATEY)
                                    throw std::runtime_error("expected only vertical menu label displacement");
                        const int steps=std::clamp(int(std::lround(scale*3.25f)),2,24);
                        Rml::Vector2i origin{0,0}, size{20,20};
                        Rml::FontGlyph glyph;
                        effects->list[1]->GetGlyphMetrics(origin,size,glyph);
                        if(-origin.x!=steps/2 || size.x!=20+2*(steps/2))
                            throw std::runtime_error("outline did not follow viewport density");
                        origin={0,0};size={20,20};
                        effects->list[0]->GetGlyphMetrics(origin,size,glyph);
                        if(-origin.x!=(steps+1)/2+std::max(1,int(std::lround(steps/5.f))))
                            throw std::runtime_error("glow did not follow viewport density");
                    };
                    check_effects();
                    context->ProcessMouseButtonDown(0,0);
                    context->Update();
                    if(!e->IsPseudoClassSet("active"))throw std::runtime_error("missing pressed state");
                    check_effects();
                    context->ProcessMouseButtonUp(0,0);
                }else if(std::abs(center.x-width/2.f)>1)throw std::runtime_error("logo off center");
            }
            std::cout<<width<<"x"<<height<<" OK\n";
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";status=1;}
    Rml::Shutdown();
    return status;
}
