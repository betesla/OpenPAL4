#include "rmlui_combat_hints.h"
#include "../session/ui_frame_manager.h"
#include "ui/rmlui/views/control_page_view.h"
#include "core/objects/object_memory.h"
#include "core/scripting/timed_callback_owner.h"
#include "core/base/preview_text_codec.h"
#include <array>
#include <cmath>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::sdl_game {
namespace {
std::string Utf8(std::u32string_view text){
    std::string result;
    for(char32_t c:text){
        const auto v=static_cast<std::uint32_t>(c);
        if(v>0x10ffffu || (v>=0xd800u && v<=0xdfffu))throw std::invalid_argument("invalid Combat hint Unicode");
        if(v<0x80u)result.push_back(static_cast<char>(v));
        else if(v<0x800u){result.push_back(static_cast<char>(0xc0u|(v>>6)));result.push_back(static_cast<char>(0x80u|(v&63u)));}
        else if(v<0x10000u){result.push_back(static_cast<char>(0xe0u|(v>>12)));result.push_back(static_cast<char>(0x80u|((v>>6)&63u)));result.push_back(static_cast<char>(0x80u|(v&63u)));}
        else{result.push_back(static_cast<char>(0xf0u|(v>>18)));result.push_back(static_cast<char>(0x80u|((v>>12)&63u)));result.push_back(static_cast<char>(0x80u|((v>>6)&63u)));result.push_back(static_cast<char>(0x80u|(v&63u)));}
    }
    return result;
}
}
struct RmlCombatHints::Impl {
    struct Hint {std::uint32_t token{};std::shared_ptr<portable::ControlPageView> view;std::string prefix,clock;std::uint8_t flag{1};bool mutating{};};
    ChapterUiFrameManager& frames;ViewFactory factory;std::array<Hint,6> hints;bool closed{};
    Impl(ChapterUiFrameManager& f,ViewFactory v):frames(f),factory(std::move(v)){if(!factory)throw std::invalid_argument("Combat hint view factory missing");}
    unsigned Find(std::uint32_t token)const{for(unsigned i=0;i<hints.size();++i)if(token && hints[i].token==token)return i;throw std::invalid_argument("foreign Combat hint");}
    std::uint32_t Create(unsigned i,std::string prefix){
        if(closed || prefix.empty())throw std::logic_error("Combat hint owner closed or prefix empty");
        auto& h=hints.at(i);if(h.token){if(h.prefix!=prefix)throw std::logic_error("Combat hint prefix changed");return h.token;}
        auto view=factory(i);if(!view)throw std::runtime_error("Combat hint view unavailable");
        const auto token=frames.Memory().Allocate(72);if(!token)throw std::bad_alloc();
        try{h.token=token;h.view=std::move(view);h.prefix=std::move(prefix);
            h.clock=i==1?"CombatHint2Clock":std::string("CombatHintClock")+h.prefix;
            if(i!=1)h.view->SetTextWrapping("EditMessage",false);
            h.view->BindOrderChanged([this,i]{auto& state=hints[i];if(!closed && !state.mutating && state.flag && state.view && state.view->Presented())Cleanup(i);});
            h.view->SetPresented(false);return token;
        }catch(...){if(h.view)h.view->BindOrderChanged({});h={};(void)frames.Memory().Free(token);throw;}
    }
    void Cleanup(unsigned i){auto& h=hints.at(i);if(!h.token)throw std::invalid_argument("unconstructed Combat hint");
        if(h.mutating)throw std::logic_error("Combat hint cleanup reentered");h.mutating=true;
        try{(void)frames.Timer().CancelEvent(h.clock);h.view->SetPresented(false);h.mutating=false;}
        catch(...){h.mutating=false;throw;}}
    void Retire(unsigned i){auto& h=hints.at(i);if(!h.token)return;Cleanup(i);h.view->BindOrderChanged({});
        const auto token=h.token;h={};(void)frames.Memory().Free(token);}
};
RmlCombatHints::RmlCombatHints(ChapterUiFrameManager& f,ViewFactory v):impl_(std::make_unique<Impl>(f,std::move(v))){}
RmlCombatHints::~RmlCombatHints(){try{Close();}catch(...){std::terminate();}}
std::uint32_t RmlCombatHints::Ensure(std::uint32_t variant){if(variant<1 || variant>2)throw std::invalid_argument("Combat hint variant");return impl_->Create(variant-1,variant==1?"combat-hint/":"combat-hint2/");}
std::uint32_t RmlCombatHints::AcquireLevelUp(unsigned slot,std::string_view prefix){if(slot>=4)throw std::out_of_range("Combat level-up hint slot");return impl_->Create(slot+2,std::string(prefix));}
void RmlCombatHints::SetFlag(std::uint32_t token,std::uint8_t flag){impl_->hints[impl_->Find(token)].flag=flag;}
void RmlCombatHints::Show(std::uint32_t token,std::u32string_view text,float x,float y,float seconds,std::uint8_t flag){
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(seconds)||seconds<0)throw std::invalid_argument("invalid Combat hint parameters");
    auto& p=*impl_;const auto i=p.Find(token);auto& h=p.hints[i];if(h.mutating)throw std::logic_error("Combat hint reentered");
    const auto value=Utf8(text);h.mutating=true;
    try{
        (void)p.frames.Timer().CancelEvent(h.clock);h.flag=flag;
        for(auto& other:p.hints)if(&other!=&h && other.view && other.view->Presented())other.view->OrderChanged();
        const char* root=i==1?"StaticPanel":"ImgFrame";const char* edit=i==1?"StaticText":"EditMessage";
        h.view->SetText(edit,value);h.view->SetPresented(true);h.view->SetVisible(root,true);h.view->SetAlwaysOnTop(root,true);
        if(i!=1){const auto extent=h.view->TextExtent(edit);const auto er=h.view->Rectangle(edit);const auto rr=h.view->Rectangle(root);
            const std::array<float,2> size{extent[0]+7.f,extent[1]+1.f};
            h.view->SetSize(edit,size);h.view->SetSize(root,{rr[2]+size[0]-er[2],rr[3]+size[1]-er[3]});}
        const auto size=h.view->Rectangle(root);
        // TallGameplay moves the spell banner up by half the vertical margin.
        // The ordinary message stays on the centred gameplay sheet. Percentage
        // anchors follow a resize while the timer is running, without a re-show.
        const float anchorY=i==1?.25f:.5f;
        if(i>=2 || !rmlui::TrySetViewportAnchor(*h.view,root,{x,anchorY},
                {-size[2]*.5f,(y-anchorY)*600.f-size[3]*.5f})){
            // Level-up points are relative to the top-left of the card row.
            const auto parent=i>=2?std::array<float,2>{800.f,600.f}:h.view->ParentSize(root);
            h.view->SetPosition(root,{x*parent[0]-size[2]*.5f,y*parent[1]-size[3]*.5f});
        }
        p.frames.Timer().Schedule(h.clock,seconds,[owner=&p,i]{owner->Cleanup(i);});h.mutating=false;
    }catch(...){h.mutating=false;try{p.Cleanup(i);}catch(...){}throw;}
}
void RmlCombatHints::ShowLevelUp(std::uint32_t token,std::string_view text,float x,float y,float seconds){if(impl_->Find(token)<2)throw std::invalid_argument("not a level-up hint");Show(token,PreviewTextCodec::DecodeUtf8(text),x,y,seconds,0);}
void RmlCombatHints::Cleanup(std::uint32_t token){impl_->Cleanup(impl_->Find(token));}
void RmlCombatHints::ReleaseLevelUp(std::uint32_t token){const auto i=impl_->Find(token);if(i<2)throw std::invalid_argument("not a level-up hint");impl_->Retire(i);}
std::shared_ptr<portable::ControlPageView> RmlCombatHints::View(unsigned i)const{return impl_->hints.at(i).view;}
void RmlCombatHints::Close(){auto& p=*impl_;if(p.closed)return;for(unsigned i=0;i<p.hints.size();++i)p.Retire(i);p.closed=true;}
}
