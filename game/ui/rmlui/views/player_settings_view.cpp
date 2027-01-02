#include "ui/rmlui/views/player_settings_view.h"
#include "ui/rmlui/views/mod_settings_bridge.h"
#include "ui/rmlui/views/session.h"
#include "ui/rmlui/views/viewport.h"
#include "ui/game/ui_i18n.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/StyleSheetContainer.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace pal4::rmlui {
namespace {
using namespace portable;
class Settings final:public PlayerSettingsView {
    Rml::Context& context_;Session session_;std::string root_;
    DisplaySettingsOwnership display_owner_;
    SelectInterfaceLanguage selectLanguage_;
    std::function<void()> onClick_;
    void Click(){if(onClick_)onClick_();}
    PlayerDisplaySettings draft_;
    std::vector<PlayerDisplayMode> modes_;
    std::vector<PlayerMonitor> monitors_;
    std::vector<PlayerSettingOption> options_;
    std::optional<PlayerDisplaySettings> apply_;
    std::vector<std::string> rows_;
    unsigned tab_{},selected_{};
    bool open_{},down_{},close_{},awaiting_{};
    bool languagesOpen_{};
    void Languages(bool show){
        languagesOpen_=show;
        if(auto* list=Find("LanguageList"))list->SetProperty("display",show?"block":"none");
    }
    void AddLanguageButton(){
        if(!selectLanguage_)return;
        auto& doc=session_.Document("player-settings");
        auto* root=Find("SettingsRoot");
        if(!root || !doc.GetStyleSheetContainer())return;
        if(auto* subtitle=root->QuerySelector(".settings-subtitle"))subtitle->SetProperty("display","none");
        auto style=Rml::Factory::InstanceStyleSheetString(R"(
            #player-settings .language-switch {position:absolute; right:24dp; top:16dp; width:202dp; height:32dp; z-index:20; pointer-events:auto;}
            #player-settings.hd-settings .language-switch {top:6dp; right:36dp; width:186dp;}
            #player-settings .language-switch button {width:100%; height:32dp; padding:0; margin:0; line-height:30dp;
                font-family:pal4-system; font-size:16dp; color:#f0fcfc; background-color:#264c52; border:1dp #73a6a6;
                border-radius:4dp; white-space:nowrap; text-align:center;}
            #player-settings .language-switch button:hover, #player-settings .language-switch button:focus {background-color:#397078; color:#fff;}
            #player-settings .language-list {position:absolute; left:0; top:34dp; width:100%; background-color:#12252c; pointer-events:auto;}
            #player-settings .language-list button {height:36dp; line-height:34dp; border-radius:0; border-width:0; background-color:#163138;}
            #player-settings .language-list button.selected {background-color:#356359;}
            #player-settings.hd-settings .language-switch button {font-size:15dp; color:#133557; background-color:#daeffb; border-color:#6088a9;}
            #player-settings.hd-settings .language-switch [data-name='LanguageMenu'] {height:28dp; line-height:26dp;}
            #player-settings.hd-settings .language-list {top:30dp; border:1dp #6088a9;}
            #player-settings.hd-settings .language-list button.selected {background-color:#8dd8f5;}
            #player-settings.hd-settings .language-switch button:hover {background-color:#fff2a8;}
            #player-settings.hd-settings.japanese .settings-tabs .settings-caption {font-size:16dp;}
        )");
        if(!style)return;
        doc.SetStyleSheetContainer(doc.GetStyleSheetContainer()->CombineStyleSheetContainer(*style));
        auto box=doc.CreateElement("div");
        box->SetClass("language-switch",true);
        std::string html="<button data-name='LanguageMenu'></button><div class='language-list' data-name='LanguageList'>";
        for(int i=0;i<i18n::kLocaleCount;++i)
            html+="<button data-name='LanguagePick"+std::to_string(i)+"'>"+
                EscapeText(i18n::LocaleName(static_cast<i18n::Locale>(i)))+"</button>";
        box->SetInnerRML(html+"</div>");
        root->AppendChild(std::move(box));
        Languages(false);
        LanguageCaption();
    }
    void LanguageCaption(){
        const auto current=i18n::ActiveLocale();
        if(auto* root=Find("SettingsRoot"))root->SetClass("japanese",current==i18n::Locale::JaJp);
        Text("LanguageMenu","Language · "+std::string(i18n::LocaleName(current))+" ▼");
        for(int i=0;i<i18n::kLocaleCount;++i)
            if(auto* b=Find("LanguagePick"+std::to_string(i)))b->SetClass("selected",i==i18n::LocaleIndex(current));
    }
    void PickLanguage(int index){
        // The header commits language only. Preserve every other pending edit.
        try{
            auto localized=selectLanguage_(index);
            for(auto& item:localized)if(item.id!="Language")
                for(const auto& old:options_)if(old.id==item.id && old.value>=0 &&
                   std::size_t(old.value)<item.choices.size()){item.value=old.value;break;}
            options_=std::move(localized);
            LanguageCaption();RenderTab();Status("");
        }catch(const std::exception&){Status(i18n::Tr("settings.status.failed"),false);}
    }
    static constexpr std::array<const char*,4> tabs_{"Display","Audio","Game","Controller"};
    Rml::Element* Find(std::string_view name){return session_.Document("player-settings").QuerySelector("[data-name=\""+std::string(name)+"\"]");}
    void Text(std::string_view name,std::string_view text){if(auto* element=Find(name)){if(auto* content=element->QuerySelector(".content"))element=content;element->SetInnerRML(EscapeText(text));}}
    void Status(std::string_view text,std::optional<bool> result={}){
        if(auto* e=Find("SettingsStatus")){e->SetClass("success",result&&*result);e->SetClass("failed",result&&!*result);}
        const bool restart_hint=tab_==0 && std::any_of(options_.begin(),options_.end(),[](const auto& option){
            return option.id=="FrameRateLimit" || option.id=="Anisotropy";
        });
        Text("SettingsStatus",text.empty()&&restart_hint?portable::i18n::Tr("settings.restart_hint"):std::string(text));
    }
    std::string Value(std::string_view row){
        namespace i18n = portable::i18n;
        if(row=="ModManager")return i18n::Tr(modSettingsSnapshot.managerAvailable?"settings.val.open_manager":"settings.val.currently_unavailable");
        if(row=="Resolution")return std::to_string(draft_.width)+" × "+std::to_string(draft_.height);
        if(row=="WindowMode")return i18n::Tr(draft_.mode==PlayerWindowMode::windowed?"settings.val.windowed":draft_.mode==PlayerWindowMode::fullscreen?"settings.val.fullscreen":"settings.val.borderless");
        if(row=="VSync")return i18n::Tr(draft_.vsync?"settings.val.on":"settings.val.off");
        if(row=="Monitor"){for(const auto& m:monitors_)if(m.id==draft_.monitor)return m.label;return i18n::Tr("settings.val.current_monitor");}
        for(const auto& o:options_)if(o.id==row&&o.value>=0&&std::size_t(o.value)<o.choices.size())return o.choices[o.value];return i18n::Tr("settings.val.unavailable");
    }
    bool Enabled(std::string_view row)const{
        if(row=="ModManager")return modSettingsSnapshot.managerAvailable;
        for(const auto& o:options_)if(o.id==row)return o.enabled;
        return true;
    }
    void Highlight(){
        if(!open_)return;Rml::ElementList buttons;session_.Document("player-settings").QuerySelectorAll(buttons,"button");for(auto* b:buttons)b->SetPseudoClass("focus",false);
        const std::string target=selected_==0?"Tab"+std::string(tabs_[tab_]):selected_<=rows_.size()?"Next"+rows_[selected_-1]:selected_==rows_.size()+1?"ApplySettings":"CloseSettings";
        if(auto* e=Find(target)){
            e->SetPseudoClass("focus",true);
            // Keep keyboard/controller selection reachable when a platform or
            // an older UI pack has more rows than fit in the viewport.
            if(selected_>0 && selected_<=rows_.size())if(auto* viewport=Find("SettingsRows")){
                const auto top=viewport->GetAbsoluteOffset(Rml::BoxArea::Content).y;
                const auto y=e->GetAbsoluteOffset(Rml::BoxArea::Border).y;
                const auto bottom=top+viewport->GetClientHeight();
                const auto end=y+e->GetBox().GetSize(Rml::BoxArea::Border).y;
                if(y<top)viewport->SetScrollTop(viewport->GetScrollTop()+y-top);
                else if(end>bottom)viewport->SetScrollTop(viewport->GetScrollTop()+end-bottom);
            }
        }
    }
    void Update(){
        for(const auto& row:rows_){Text(row+"Value",Value(row));for(const auto* prefix:{"Previous","Next"})if(auto* b=Find(std::string(prefix)+row))b->SetPseudoClass("disabled",awaiting_||!Enabled(row));}
        for(const auto* name:{"ApplySettings","CloseSettings"})if(auto* b=Find(name))b->SetPseudoClass("disabled",awaiting_);Highlight();
    }
    void RenderTab(){
        rows_.clear();std::string html;
        auto& doc=session_.Document("player-settings");
        auto* panel=Find("SettingsRoot");
        const bool hd=panel&&panel->IsClassSet("hd-settings");
        if(hd)panel->SetClass("latin-settings",!i18n::IsCjkLocale(i18n::ActiveLocale()));
        const auto arrow=[&](const char* id,const char* fallback){
            auto* source=doc.GetElementById(id);
            return source?source->GetInnerRML():std::string(fallback);
        };
        const auto left=arrow("settings-left","&lt;"),right=arrow("settings-right","&gt;");
        const auto row=[&](const std::string& id,const std::string& label){
            rows_.push_back(id);
            // Leave room for the full enhancement label even with older installed UI packs.
            const auto choiceStyle=id=="FieldBattleMusicResume"&&!hd?" style='width:168dp'":"";
            html+="<div class='settings-field"+(id=="Monitor"?std::string(" settings-monitor-field"):std::string())+
                "'><div class='settings-label'>"+EscapeText(label)+"</div><div class='settings-choice'"+choiceStyle+
                "><button class='settings-arrow' data-name='Previous"+id+"'>"+left+"</button><div class='settings-value"+
                (id=="Monitor"?" settings-monitor-value":"")+"' data-name='"+id+
                "Value'></div><button class='settings-arrow' data-name='Next"+id+"'>"+right+"</button></div></div>";
        };
        if(tab_==0 && display_owner_==DisplaySettingsOwnership::system)
#if defined(PAL4_IOS)
            html="<div class='settings-empty'>"+EscapeText(portable::i18n::Tr("settings.empty.ios"))+"</div>";
#elif defined(__ANDROID__)
            html="<div class='settings-empty'>"+EscapeText(portable::i18n::Tr("settings.empty.android"))+"</div>";
#else
            html="<div class='settings-empty'>"+EscapeText(portable::i18n::Tr("settings.empty.switch"))+"</div>";
#endif
        else if(tab_==0){row("Monitor",portable::i18n::Tr("settings.row.monitor"));row("Resolution",portable::i18n::Tr("settings.row.resolution"));row("WindowMode",portable::i18n::Tr("settings.row.window_mode"));row("VSync",portable::i18n::Tr("settings.row.vsync"));}
        // A system-owned display still has game-side rendering choices.
        for(const auto& o:options_)if(o.section==tabs_[tab_])row(o.id,o.label);
#if defined(PAL4_MOD_COMBAT) && defined(_WIN32)
        if(tab_==2){
            row("ModManager",portable::i18n::Tr("settings.row.mod_manager"));
            html+="<div class='settings-empty'>";
            html+=EscapeText(portable::i18n::Tr("settings.mod.hint"))+"<br/>";
            if(!modSettingsSnapshot.runtimeKnown)html+=EscapeText(portable::i18n::Tr("settings.mod.unknown"));
            else {
                html+=EscapeText(portable::i18n::Tr("settings.mod.lock"))+EscapeText(modSettingsSnapshot.activeLock);
                for(const auto& entry:modSettingsSnapshot.entries){
                    html+="<br/>"+EscapeText(entry.id)+"："+EscapeText(entry.status);
                    if(!entry.reason.empty())html+="（"+EscapeText(entry.reason)+"）";
                }
            }
            html+="</div>";
        }
#endif
        if(html.empty())html="<div class='settings-empty'>"+EscapeText(portable::i18n::Tr("settings.empty.none"))+"</div>";
        auto* viewport=Find("SettingsRows");
        viewport->SetInnerRML(html);
        viewport->SetScrollTop(0);
        if(hd){
            // Variable platform option counts share one centred frame. Leave
            // room for the notice on platforms that own the display mode.
            const auto lines=rows_.size()+(tab_==0&&display_owner_==DisplaySettingsOwnership::system?1u:0u);
            const auto height=190+38*std::clamp(int(lines),3,8);
            panel->SetProperty("height",std::to_string(height)+"dp");
            panel->SetProperty("margin-top",std::to_string(-height/2)+"dp");
        }
        for(unsigned i=0;i<tabs_.size();++i)if(auto* b=Find("Tab"+std::string(tabs_[i])))b->SetClass("selected",tab_==i);
        selected_=std::min(selected_,unsigned(rows_.size()+2));Update();context_.Update();
    }
    void SelectTab(unsigned tab){if(awaiting_)return;tab_=tab;selected_=0;RenderTab();Status("");Click();}
    void SwitchTab(int delta){SelectTab((int(tab_)+delta+4)%4);}
    void Change(const std::string& row,int delta){
        if(awaiting_||!Enabled(row))return;const auto cycle=[&](int i,int n){return (i+delta+n)%n;};
        if(row=="ModManager"){modManagerRequested=true;Status(portable::i18n::Tr("settings.val.use_offline_manager"));return;}
        if(row=="Resolution"){const auto f=std::find(modes_.begin(),modes_.end(),PlayerDisplayMode{draft_.width,draft_.height});const auto& m=modes_[cycle(f==modes_.end()?0:int(f-modes_.begin()),int(modes_.size()))];draft_.width=m.width;draft_.height=m.height;}
        else if(row=="WindowMode")draft_.mode=PlayerWindowMode(cycle(int(draft_.mode),3));
        else if(row=="VSync")draft_.vsync=!draft_.vsync;
        else if(row=="Monitor"&&!monitors_.empty()){const auto f=std::find_if(monitors_.begin(),monitors_.end(),[&](const auto& m){return m.id==draft_.monitor;});draft_.monitor=monitors_[cycle(f==monitors_.end()?0:int(f-monitors_.begin()),int(monitors_.size()))].id;}
        else for(auto& o:options_)if(o.id==row&&!o.choices.empty())o.value=o.wrap?cycle(o.value,int(o.choices.size())):std::clamp(o.value+delta,0,int(o.choices.size())-1);
        Status("");Update();Click();
    }
    void Apply(){if(!open_||awaiting_)return;apply_=draft_;awaiting_=true;selected_=unsigned(rows_.size()+1);Update();Status(portable::i18n::Tr("settings.status.applying"));}
    void Close(){if(!open_||awaiting_)return;close_=true;Hide();Click();}
    void Events(){for(const auto& e:session_.DrainEvents()){
        if(e.type!="click"||!open_||awaiting_)continue;
        if(e.control=="LanguageMenu"){Languages(!languagesOpen_);continue;}
        if(languagesOpen_){
            Languages(false);
            for(int i=0;i<i18n::kLocaleCount;++i)if(e.control=="LanguagePick"+std::to_string(i)){PickLanguage(i);break;}
            continue;
        }
        if(e.control=="ApplySettings"){Apply();continue;}if(e.control=="CloseSettings"){Close();continue;}
        bool tab=false;for(unsigned i=0;i<tabs_.size();++i)if(e.control=="Tab"+std::string(tabs_[i])){SelectTab(i);tab=true;break;}if(tab)continue;
        for(unsigned i=0;i<rows_.size();++i)if(e.control=="Previous"+rows_[i]||e.control=="Next"+rows_[i]){selected_=i+1;Change(rows_[i],e.control.starts_with("Next")?1:-1);break;}
    }}
public:
    Settings(Rml::Context& c,std::string root,DisplaySettingsOwnership display_owner,SelectInterfaceLanguage selectLanguage,std::function<void()> onClick)
        :context_(c),session_(c,root),root_(std::move(root)),display_owner_(display_owner),selectLanguage_(std::move(selectLanguage)),onClick_(std::move(onClick)){if(root_.empty())throw std::invalid_argument("settings asset root missing");if(root_.back()!='/')root_+='/';}
    ~Settings()override{try{Hide();}catch(...) {}}
    void Configure(std::vector<PlayerMonitor> monitors,std::vector<PlayerSettingOption> options)override{
        for(const auto& o:options)if(o.id.empty()||o.choices.empty()||o.value<0||std::size_t(o.value)>=o.choices.size())throw std::invalid_argument("invalid player setting option");monitors_=std::move(monitors);options_=std::move(options);
    }
    std::vector<PlayerSettingOption> Options()const override{return options_;}
    void Show(const PlayerDisplaySettings& current,const std::vector<PlayerDisplayMode>& modes)override{
        if(current.width<=0||current.height<=0||static_cast<unsigned>(current.mode)>2)throw std::invalid_argument("invalid display settings");
        modes_.clear();for(const auto& m:modes){if(m.width<=0||m.height<=0)throw std::invalid_argument("invalid display mode");if(std::find(modes_.begin(),modes_.end(),m)==modes_.end())modes_.push_back(m);}
        const PlayerDisplayMode active{current.width,current.height};if(std::find(modes_.begin(),modes_.end(),active)==modes_.end())modes_.insert(modes_.begin(),active);
        const bool reopening=open_;const auto old_tab=tab_;Hide();draft_=current;apply_.reset();close_=awaiting_=false;tab_=reopening?old_tab:0;selected_=0;
        const auto size=context_.GetDimensions();session_.Resize(size.x,size.y);session_.Open("player-settings",root_+"layouts/PlayerSettings.rml");open_=true;
        // Installed UI packs may predate the extra graphics controls.
        // Include the four native desktop controls or the system-managed notice.
        const auto display_rows=std::count_if(options_.begin(),options_.end(),[](const auto& o){return o.section=="Display";});
        const auto rows=display_rows+(display_owner_==DisplaySettingsOwnership::app?4:1);
        if(rows>5){
            if(auto* root=Find("SettingsRoot");root&&!root->IsClassSet("hd-settings")){
                const int height=std::min(570,450+40*(int(rows)-6));
                root->SetProperty("top",std::to_string((600-height)/2)+"dp");
                root->SetProperty("height",std::to_string(height)+"dp");
            }
        }
        AddLanguageButton();
        RenderTab();Status("");
    }
    void Hide()override{if(open_){PointerCancel();session_.Close("player-settings");open_=false;}}
    bool Visible()const noexcept override{return open_;}
    std::optional<PlayerDisplaySettings> TakeApplyRequest()override{return std::exchange(apply_,{});}
    bool TakeClose()override{return std::exchange(close_,false);}
    void SetApplyResult(bool ok,std::string_view text)override{
        awaiting_=false;
        if(open_){
            Update();Status(text.empty()?portable::i18n::Tr(ok?"settings.status.applied":"settings.status.failed"):std::string(text),ok);
            if(ok)Click(); // Use the newly applied sound volume.
        }
    }
    void Draw(float dt)override{if(!open_)return;if(!std::isfinite(dt)||dt<0)throw std::invalid_argument("invalid settings time");const auto s=context_.GetDimensions();session_.Resize(s.x,s.y);session_.AdvanceTime(dt);context_.Update();context_.Render();}
    void PointerMove(float x,float y)override{if(!open_)return;if(!std::isfinite(x)||!std::isfinite(y))throw std::invalid_argument("invalid settings pointer");const auto s=context_.GetDimensions();session_.Resize(s.x,s.y);context_.Update();const auto p=UiViewport(s.x,s.y).ToPixels(x,y);context_.ProcessMouseMove(int(p[0]),int(p[1]),0);Events();}
    void PointerDown()override{
        if(open_&&!down_){
            if(auto* panel=Find("SettingsRoot"))panel->SetClass("keyboard",false);
            down_=true;context_.ProcessMouseButtonDown(0,0);Events();
        }
    }
    void PointerUp()override{if(down_){down_=false;context_.ProcessMouseButtonUp(0,0);Events();}}
    void PointerCancel()override{if(!open_||!down_)return;session_.SetPageVisible("player-settings",false);context_.ProcessMouseButtonUp(0,0);down_=false;session_.SetPageVisible("player-settings",true);session_.DrainEvents();}
    void Key(PlayerSettingsKey k)override{
        if(languagesOpen_){Languages(false);if(k==PlayerSettingsKey::close)return;}
        if(!open_||awaiting_)return;const auto n=unsigned(rows_.size()+3);
        if(auto* panel=Find("SettingsRoot"))panel->SetClass("keyboard",true);
        switch(k){
        case PlayerSettingsKey::tab_previous:SwitchTab(-1);break;
        case PlayerSettingsKey::tab_next:SwitchTab(1);break;
        case PlayerSettingsKey::previous:selected_=(selected_+n-1)%n;Highlight();break;
        case PlayerSettingsKey::next:selected_=(selected_+1)%n;Highlight();break;
        case PlayerSettingsKey::decrease:case PlayerSettingsKey::increase:if(selected_==0)SwitchTab(k==PlayerSettingsKey::increase?1:-1);else if(selected_<=rows_.size())Change(rows_[selected_-1],k==PlayerSettingsKey::increase?1:-1);break;
        case PlayerSettingsKey::activate:if(selected_==0)SwitchTab(1);else if(selected_<=rows_.size())Change(rows_[selected_-1],1);else if(selected_==rows_.size()+1)Apply();else Close();break;
        case PlayerSettingsKey::close:Close();break;}
    }
};
}
std::unique_ptr<portable::PlayerSettingsView> CreatePlayerSettingsView(
    Rml::Context& c,std::string root,DisplaySettingsOwnership display_owner,SelectInterfaceLanguage selectLanguage,std::function<void()> onClick){
    return std::make_unique<Settings>(c,std::move(root),display_owner,std::move(selectLanguage),std::move(onClick));
}
}
