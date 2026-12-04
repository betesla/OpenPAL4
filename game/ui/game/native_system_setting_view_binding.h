#pragma once
#include "ui/game/system_menu_view.h"
#include <map>
#include <optional>
#include <stdexcept>
namespace pal4 {
// Page-owned source identities and compatibility fields, never DLL addresses.
class NativeSystemSettingViewBinding final {
    portable::DialogAssets assets_;
    std::map<unsigned,std::string> names_;
    std::map<unsigned,unsigned> ids_;
    std::map<unsigned,bool> visible_,highlight_;
    std::array<unsigned,2> sliders_{};
    std::array<unsigned,2> thumbs_{0x1000000u,0x1001000u};
public:
    const std::shared_ptr<portable::SystemMenuView> view;
    NativeSystemSettingViewBinding(std::shared_ptr<portable::SystemMenuView> v,portable::UiReader reader):assets_(std::move(reader)),view(std::move(v)){
        if(!view)throw std::invalid_argument("SystemSetting ordinary view required");unsigned key=0x10000;
        for(const auto& c:assets_.ControlTree("SystemSetting")){names_[key]=c.name;visible_[key]=true;key+=0x1000;}
        for(unsigned i=0;i<2;++i){sliders_[i]=Window("ScroolAudio"+std::to_string(i+1));names_[thumbs_[i]]="ScroolAudioThumb"+std::to_string(i);}
    }
    const std::string& Name(unsigned w)const{return names_.at(w);}
    unsigned Window(std::string_view n)const{if(n.starts_with("SystemSetting/"))n.remove_prefix(14);for(const auto& [w,name]:names_)if(name==n)return w;throw std::out_of_range("SystemSetting source control missing");}
    void Id(unsigned w,unsigned id){(void)Name(w);ids_[w]=id;}
    std::optional<unsigned> Word(unsigned a)const{
        for(unsigned i=0;i<2;++i){if(a==sliders_[i]+1212)return thumbs_[i];if(a==thumbs_[i]+68)return sliders_[i];}
        if(a>=280&&names_.contains(a-280)){const auto it=ids_.find(a-280);if(it==ids_.end())throw std::out_of_range("SystemSetting source ID unset");return it->second;}return {};
    }
    unsigned Thumb(unsigned i)const{return thumbs_.at(i);}
    void Visible(unsigned w,bool v){visible_[w]=v;view->SetSourceVisible(Name(w),v);}
    bool Visible(unsigned w)const{(void)Name(w);const auto i=visible_.find(w);return view->Presented()&&(i==visible_.end()||i->second);}
    void Image(unsigned w,std::string_view set,std::string_view name);
    unsigned Main(unsigned w)const{const char* n[]{"BtnSaveData","BtnLoadData","BtnSystemSetting","BtnExit"};for(unsigned i=0;i<4;++i)if(Name(w)==n[i])return i;throw std::invalid_argument("SystemSetting main source control");}
    void Enabled(unsigned w,bool v){view->SetEnabled(Main(w),v);}
    bool Disabled(unsigned w)const{return !view->Snapshot().enabled.at(Main(w));}
    void Selected(unsigned w,bool v){const auto& n=Name(w);const char* main[]{"BtnSaveData","BtnLoadData","BtnSystemSetting","BtnExit"};for(unsigned i=0;i<4;++i)if(n==main[i]){view->SetSelected(i,v);return;}const char* option[]{"BtnSeq1","BtnSeq2","BtnSeq3","BtnClip1","BtnClip2","BtnAuto1","BtnAuto2","BtnAuto3","BtnIntro1","BtnIntro2"};for(unsigned i=0;i<10;++i)if(n==option[i]){view->SetOptionSelected(i,v);return;}throw std::invalid_argument("SystemSetting selected source control");}
    unsigned char Byte(unsigned a)const{
        if(a>=1201&&names_.contains(a-1201)){const auto i=highlight_.find(a-1201);return i!=highlight_.end()&&i->second?1:0;}
        if(a>=1202&&names_.contains(a-1202)){const auto& n=Name(a-1202);const auto s=view->Snapshot();const char* option[]{"BtnSeq1","BtnSeq2","BtnSeq3","BtnClip1","BtnClip2","BtnAuto1","BtnAuto2","BtnAuto3","BtnIntro1","BtnIntro2"};for(unsigned i=0;i<10;++i)if(n==option[i])return s.option_selected[i]?1:0;return s.selected.at(Main(a-1202))?1:0;}
        throw std::out_of_range("SystemSetting source byte");
    }
    bool OwnsByte(unsigned a)const{return (a>=1201&&names_.contains(a-1201))||(a>=1202&&names_.contains(a-1202));}
    void Byte(unsigned a,unsigned char v){if(a<1201||!names_.contains(a-1201))throw std::out_of_range("SystemSetting source highlight");const auto w=a-1201;highlight_[w]=v!=0;for(unsigned i=0;i<2;++i)if(w==thumbs_[i]){view->SetSliderHighlighted(i,v!=0);return;}const auto& n=Name(w);const char* main[]{"BtnSaveData","BtnLoadData","BtnSystemSetting","BtnExit"};for(unsigned i=0;i<4;++i)if(n==main[i]){view->SetHighlighted(i,v!=0);return;}const char* option[]{"BtnSeq1","BtnSeq2","BtnSeq3","BtnClip1","BtnClip2","BtnAuto1","BtnAuto2","BtnAuto3","BtnIntro1","BtnIntro2"};for(unsigned i=0;i<10;++i)if(n==option[i]){view->SetOptionHighlighted(i,v!=0);return;}throw std::invalid_argument("SystemSetting highlight source control");}
};
}
