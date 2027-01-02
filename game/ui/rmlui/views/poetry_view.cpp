#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/views/poetry_view.h"
#include "ui/rmlui/views/session.h"
#include "ui/game/ui_i18n.h"
#include <RmlUi/Core.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::rmlui {
namespace {
class Poetry final : public portable::PoetryView {
    Rml::Context& context_;std::string root_;Session session_;
    portable::PoetrySnapshot state_;
    void ApplyAlpha(unsigned i){
        session_.Element("poetry",Name(i)).SetProperty(Rml::PropertyId::Opacity,Rml::Property(state_.alpha[i],Rml::Unit::NUMBER));
        if(state_.document_open && (!portable::i18n::IsCjkLocale(portable::i18n::ActiveLocale()) ||
           portable::i18n::ActiveLocale()==portable::i18n::Locale::JaJp)){
            const unsigned lineIdx = i / 7u;
            if(auto* lineEl=session_.Document("poetry").QuerySelector("[data-i18n-poetry-line=\""+std::to_string(lineIdx+1)+"\"]")){
                float sum=0.f;
                for(unsigned k=0;k<7u;++k)sum+=state_.alpha[lineIdx*7u+k];
                lineEl->SetProperty(Rml::PropertyId::Opacity,Rml::Property(sum/7.f,Rml::Unit::NUMBER));
            }
        }
    }
    static std::string Name(unsigned i) {
        if(i>=28)throw std::out_of_range("poetry letter index");
        return (i<9?"No0":"No")+std::to_string(i+1);
    }
    void Open() {
        if(state_.document_open)return;
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        session_.OpenHidden("poetry",root_+"/layouts/PoetryWindow"+std::to_string(state_.index)+".rml");
        state_.document_open=true;
        session_.Document("poetry").SetProperty("pointer-events","none");
        session_.SetEnabled("poetry","Root",state_.enabled);
        for(unsigned i=0;i<28;++i){session_.Element("poetry",Name(i)).SetProperty("pointer-events","none");ApplyAlpha(i);}
    }
public:
    // The document owns the letter images. Poetry advances opacity through
    // the script timer, never Session::AdvanceTime or the sprite sequences.
    // Keep the document path, but don't load the game's animation catalog.
    Poetry(Rml::Context& c,std::string root,unsigned index):context_(c),root_(std::move(root)),session_(c) {state_.index=index;state_.alpha.fill(1);}
    void SetEnabled(bool enabled)override{state_.enabled=enabled;Open();session_.SetEnabled("poetry","Root",enabled);}
    void SetLetterAlpha(unsigned i,float alpha)override{
        if(!std::isfinite(alpha)||alpha<0||alpha>1)throw std::invalid_argument("poetry alpha");
        state_.alpha.at(i)=alpha;Open();ApplyAlpha(i);
    }
    float LetterAlpha(unsigned i)override{
        if(!state_.document_open)throw std::logic_error("poetry alpha requires its live document");
        const auto* property=session_.Element("poetry",Name(i)).GetLocalProperty("opacity");
        if(!property)throw std::logic_error("poetry opacity missing");return property->Get<float>();
    }
    void SetPresented(bool value)override{
        if(value){Open();state_.presented=true;session_.SetPageVisible("poetry",true);session_.Document("poetry").PullToFront();}
        else{state_.presented=false;if(state_.document_open){session_.Close("poetry");context_.Update();state_.document_open=false;}}
    }
    portable::PoetrySnapshot Snapshot()const override{return state_;}
    std::array<float,4> LetterRectangle(unsigned i)override{
        Open();context_.Update();auto& e=session_.Element("poetry",Name(i));
        const auto p=e.GetAbsoluteOffset(Rml::BoxArea::Border),s=e.GetBox().GetSize(Rml::BoxArea::Border);const auto v=context_.GetDimensions();
        return UiViewport(v.x,v.y).ToSourceRectangle(p.x,p.y,s.x,s.y);
    }
    void Draw(float elapsed)override{
        if(!state_.presented)return;if(!std::isfinite(elapsed)||elapsed<0)throw std::invalid_argument("poetry time");
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);
        session_.Document("poetry").PullToFront();context_.Update();context_.Render();
    }
};
}
std::shared_ptr<portable::PoetryView> CreatePoetryView(Rml::Context& c,std::string root,unsigned index){return std::make_shared<Poetry>(c,std::move(root),index);}
}
