#include "ui/rmlui/views/viewport.h"
#include "ui/rmlui/host/win32_ui.h"
#include "ui/rmlui/views/draw_overlay_view.h"
#include "ui/rmlui/host/d3d9_host.h"
#include "ui/rmlui/views/menu_views.h"
#include "ui/rmlui/views/player_settings_view.h"
#include "ui/rmlui/views/poetry_view.h"
#include "ui/rmlui/views/dialogue_view.h"
#include "ui/game/dialog.h"
#include "ui/game/introduction_page.h"
#include "ui/rmlui/views/introduction_view.h"
#include "ui/rmlui/views/text_window_view.h"
#include "ui/rmlui/views/prompt_view.h"
#include "ui/rmlui/views/slot_list_view.h"
#include "ui/rmlui/views/system_menu_view.h"
#include "ui/rmlui/views/system_overlay_view.h"
#include "ui/rmlui/views/role_state_view.h"
#include "ui/rmlui/views/popup_menu_view.h"
#include "ui/rmlui/views/property_view.h"
#include "ui/rmlui/views/inventory_view.h"
#include "ui/rmlui/views/control_page_view.h"
#include "ui/rmlui/views/role_selector_view.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <d3d9.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <stdexcept>
#include <iostream>
#include <utility>

namespace pal4::rmlui {
namespace {
class Win32Ui final : public INativeUiPresentation {
    D3D9Host host_; // Dies after its views, before the borrowed game device.
    HWND game_window_{};
    unsigned story_speed_{1};
    std::shared_ptr<portable::DrawOverlayView> speed_overlay_;
    Rml::Element* FindNamedControl(std::string_view name) {
        const auto slash=name.find('/');
        if(slash==name.npos || slash==0 || slash+1==name.size())return nullptr;
        const auto page=name.substr(0,slash),control=name.substr(slash+1);
        auto visit=[&](auto&& self,Rml::Element& node)->Rml::Element* {
            if(node.GetAttribute<Rml::String>("data-name","")==control)return &node;
            for(int i=0;i<node.GetNumChildren();++i)if(auto* found=self(self,*node.GetChild(i)))return found;
            return nullptr;
        };
        for(int i=host_.Context().GetNumDocuments()-1;i>=0;--i){
            auto* doc=host_.Context().GetDocument(i);
            if(!doc || !doc->IsVisible())continue;
            // Converted documents retain the source XML title and local names;
            // the gamepad controller supplies the original layout/name pair.
            std::string_view title(doc->GetTitle());
            if(title.ends_with(".xml"))title.remove_suffix(4);
            if(std::equal(title.begin(),title.end(),page.begin(),page.end(),
                [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);}))
                if(auto* found=visit(visit,*doc))return found;
        }
        return nullptr;
    }
    std::shared_ptr<portable::DrawOverlayView> draw_overlay_;
    struct PersistentOverlay {std::weak_ptr<portable::DrawOverlayView> view;bool observed{};};
    std::vector<PersistentOverlay> persistent_overlays_;
    bool PersistentOverlayVisible()const{for(const auto& entry:persistent_overlays_)if(const auto view=entry.view.lock();view&&view->Pending())return true;return false;}
    std::unique_ptr<portable::MainMenuView> view_;
    std::unique_ptr<portable::PlayerSettingsView> player_settings_;
    std::function<portable::PlayerDisplaySettings()> current_display_settings_;
    std::function<std::vector<portable::PlayerDisplayMode>()> display_modes_;
    std::function<void(const portable::PlayerDisplaySettings&)> request_display_settings_;
    std::function<std::vector<portable::PlayerMonitor>()> player_monitors_;
    std::function<std::vector<portable::PlayerSettingOption>()> player_options_;
    std::function<void(const std::vector<portable::PlayerSettingOption>&)> request_player_options_;
    bool settings_menu_suspended_{};
    bool PlayerSettingsAvailable()const{return current_display_settings_&&display_modes_&&request_display_settings_;}
    bool PlayerSettingsVisible()const{return player_settings_&&player_settings_->Visible();}
    std::unique_ptr<portable::LoadingView> loading_;
    std::weak_ptr<portable::PoetryView> poetry_;
    std::weak_ptr<portable::ControlPageView> temperature_;
    std::weak_ptr<portable::ControlPageView> quick_combat_;
    bool QuickCombatVisible()const{const auto v=quick_combat_.lock();return v&&v->Presented();}
    std::array<std::weak_ptr<portable::ControlPageView>,2> status_windows_;
    std::weak_ptr<portable::ControlPageView> status_pointer_owner_,status_key_owner_;
    bool status_pointer_{};unsigned status_key_{};
    std::array<std::uint64_t,2> status_revisions_{};std::uint64_t status_key_revision_{};
    std::shared_ptr<portable::ControlPageView> ActiveStatusWindow()const{for(const auto& weak:status_windows_)if(auto v=weak.lock();v&&v->Presented())return v;return {};}
    bool TemperatureVisible()const{const auto v=temperature_.lock();return v&&v->Presented();}
    bool PoetryVisible()const{const auto view=poetry_.lock();return view&&view->Snapshot().presented;}
    portable::DialogAssets dialog_assets_;
    portable::DialogServices dialog_;
    std::unique_ptr<portable::DialogueView> dialogue_view_;
    std::unique_ptr<IntroductionPage> introduction_;
    std::function<void()> introduction_close_;
    std::function<void(bool)> introduction_panel_changed_;
    bool introduction_visible_{};
    std::unique_ptr<portable::TextWindowView> tutorial_,hint_,minimap_hint_;
    portable::TutorialView tutorial_state_{},hint_state_{},minimap_hint_state_{};
    std::function<void()> hint_order_changed_;
    std::vector<std::weak_ptr<portable::PromptView>> prompts_;
    std::uint64_t prompt_order_{};
    std::weak_ptr<portable::SlotListView> load_list_,save_list_;
    std::weak_ptr<portable::SystemMenuView> system_menu_;
    std::weak_ptr<portable::RoleStateView> role_;
    std::weak_ptr<portable::PopupMenuView> popup_;
    std::weak_ptr<portable::PropertyView> property_;
    std::weak_ptr<portable::InventoryPageView> equipment_;
    std::weak_ptr<portable::ControlPageView> magic_,mission_,smith_,shop_selector_,trade_,inn_,choice_,world_map_,hud_,minimap_,help_,combat_action_,combat_main_,combat_role_;
    std::weak_ptr<portable::ControlPageView> jump_progress_,puzzle_,jigsaw_;
    std::weak_ptr<portable::ControlPageView> picture_preview_,picture_view_,movie_preview_,movie_play_,cast_,quiz_;
    std::weak_ptr<portable::ControlPageView> combat_output_;
    std::weak_ptr<portable::ControlPageView> combat_ending_,combat_ending_capture_;bool combat_ending_pointer_{};
    std::array<std::weak_ptr<portable::ControlPageView>,6> combat_hints_;
    std::array<std::weak_ptr<portable::ControlPageView>,3> combat_selectors_;
    std::weak_ptr<portable::ControlPageView> combat_selector_capture_;bool combat_selector_pointer_{};
    bool combat_output_pointer_{};
    unsigned combat_output_keyup_{};
    bool combat_action_pointer_{},combat_main_pointer_{},combat_role_pointer_{};
    bool hud_pointer_{};
    std::weak_ptr<portable::ControlPageView> hud_capture_;
    std::weak_ptr<portable::RoleSelectorView> selector_;
    std::unique_ptr<portable::SystemOverlayView> overlay_;bool overlay_pointer_{};
    portable::UiReader reader_;
    std::function<void()> confirm_dialogue_;
    bool dialogue_attached_{},dialogue_ready_{};
    std::function<void(int)> command_;
    std::function<void(SoundEvent)> feedback_;
    std::shared_ptr<portable::ControlPageView> MakeControlPage(std::string layout,std::function<void()> activated={},RootSizing sizing=RootSizing::converted){
        auto view=CreateControlPageView(host_.Context(),host_.AssetRoot(),reader_,std::move(layout),std::move(activated),sizing);
        view->BindControlFeedback([this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});return view;
    }
    std::function<bool()> picture_unlocked_;
    float elapsed_{};
    bool visible_{};
    bool loading_ready_{};
    float progress_{};
public:
    void BindControlFeedback(std::function<void(SoundEvent)> callback)override{feedback_=std::move(callback);}
    std::shared_ptr<portable::RoleSelectorView> CreateRoleSelector()override{
        const auto owner=std::make_shared<std::weak_ptr<portable::RoleSelectorView>>();
        auto view=CreateRoleSelectorView(host_.Context(),host_.AssetRoot(),reader_,[this,owner]{
            const auto current=owner->lock();if(!current)return;NotifyHintOrderChanged();CancelPointers();
            if(const auto previous=selector_.lock();previous&&previous!=current)previous->SetPresented(false);
            selector_=current;
        },[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});*owner=view;if(selector_.expired())selector_=view;return view;
    }
    std::shared_ptr<portable::RoleSelectorView> RoleSelector()const override{return selector_.lock();}
    bool SelectorVisible()const{auto view=selector_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateShopSelector()override{if(auto view=shop_selector_.lock())return view;auto view=MakeControlPage("TradeSelectWindow",[this]{NotifyHintOrderChanged();CancelPointers();});shop_selector_=view;return view;}
    std::shared_ptr<portable::ControlPageView> ShopSelector()const override{return shop_selector_.lock();}
    bool ShopSelectorVisible()const{auto view=shop_selector_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateSmith()override{if(auto view=smith_.lock())return view;auto view=MakeControlPage("SmithWindow",[this]{NotifyHintOrderChanged();CancelPointers();});smith_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Smith()const override{return smith_.lock();}
    bool SmithVisible()const{auto view=smith_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateSceneHud()override{if(auto view=hud_.lock())return view;auto view=MakeControlPage("portrait",{},RootSizing::source_maximum);hud_=view;return view;}
    std::shared_ptr<portable::ControlPageView> SceneHud()const override{return hud_.lock();}
    std::shared_ptr<portable::ControlPageView> CreateMinimap()override{if(auto view=minimap_.lock())return view;auto view=MakeControlPage("minimap",{},RootSizing::source_maximum);minimap_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Minimap()const override{return minimap_.lock();}
    std::shared_ptr<portable::ControlPageView> CreateCombatRole()override{if(auto view=combat_role_.lock())return view;auto view=MakeControlPage("CombatRoleState",[this]{NotifyHintOrderChanged();},RootSizing::source_maximum);combat_role_=view;return view;}
    std::shared_ptr<portable::ControlPageView> CombatRole()const override{return combat_role_.lock();}
    bool CombatRoleVisible()const{auto view=combat_role_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateCombatSelector(unsigned i){if(auto view=combat_selectors_.at(i).lock())return view;const char* names[]{"CombatMagicSelectWindow","CombatPropertySelectWindow","CombatStuntSelectWindow"};auto view=MakeControlPage(names[i],[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);combat_selectors_[i]=view;return view;}
    std::shared_ptr<portable::ControlPageView> ActiveCombatSelector()const{for(const auto& weak:combat_selectors_)if(auto view=weak.lock();view&&view->Presented())return view;return {};}
    bool CombatSelectorVisible()const{return bool(ActiveCombatSelector());}
    std::shared_ptr<portable::ControlPageView> CreateCombatMagicSelector()override{return CreateCombatSelector(0);}
    std::shared_ptr<portable::ControlPageView> CombatMagicSelector()const override{return combat_selectors_[0].lock();}
    std::shared_ptr<portable::ControlPageView> CreateCombatPropertySelector()override{return CreateCombatSelector(1);}
    std::shared_ptr<portable::ControlPageView> CombatPropertySelector()const override{return combat_selectors_[1].lock();}
    std::shared_ptr<portable::ControlPageView> CreateCombatStuntSelector()override{return CreateCombatSelector(2);}
    std::shared_ptr<portable::ControlPageView> CombatStuntSelector()const override{return combat_selectors_[2].lock();}
    std::shared_ptr<portable::ControlPageView> CreateCombatEventOutput()override{if(auto view=combat_output_.lock())return view;auto view=MakeControlPage("CombatEventOutput",[this]{NotifyHintOrderChanged();});combat_output_=view;return view;}
    std::shared_ptr<portable::ControlPageView> CombatEventOutput()const override{return combat_output_.lock();}
    bool CombatEventOutputVisible()const{auto view=combat_output_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateCombatMain()override{if(auto view=combat_main_.lock())return view;auto view=MakeControlPage("CombatMainWindow",[this]{NotifyHintOrderChanged();});combat_main_=view;return view;}
    std::shared_ptr<portable::ControlPageView> CombatMain()const override{return combat_main_.lock();}
    bool CombatMainVisible()const{auto view=combat_main_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateCombatAction()override{if(auto view=combat_action_.lock())return view;auto view=MakeControlPage("CombatActionConsoleWindow",[this]{NotifyHintOrderChanged();});combat_action_=view;return view;}
    std::shared_ptr<portable::ControlPageView> CombatAction()const override{return combat_action_.lock();}
    bool CombatActionVisible()const{auto view=combat_action_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateCombatEnding()override{if(auto view=combat_ending_.lock())return view;auto view=MakeControlPage("CombatEndingWindow",[this]{NotifyHintOrderChanged();},RootSizing::source_maximum);combat_ending_=view;return view;}
    std::shared_ptr<portable::ControlPageView> CombatEnding()const override{return combat_ending_.lock();}
    bool CombatEndingVisible()const{auto view=combat_ending_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateCombatHint(unsigned index)override{
        if(index>=combat_hints_.size())throw std::out_of_range("Combat hint index");
        // A new source-layout lifetime must not inherit retained text/geometry.
        auto view=MakeControlPage(
            index==1u?"Combathint2Window":"CombathintWindow",[this]{NotifyHintOrderChanged();});
        combat_hints_[index]=view;return view;
    }
    std::shared_ptr<portable::ControlPageView> CombatHint(unsigned index)const override{return combat_hints_.at(index).lock();}
    bool CombatHintsVisible()const{for(const auto& weak:combat_hints_)if(auto view=weak.lock();view&&view->Presented())return true;return false;}
    std::shared_ptr<portable::ControlPageView> CreateHelp()override{if(auto view=help_.lock())return view;auto view=MakeControlPage("HelpWindow",[this]{NotifyHintOrderChanged();CancelPointers();});help_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Help()const override{return help_.lock();}
    bool HelpVisible()const{auto view=help_.lock();return view&&view->Presented();}
    bool MinimapVisible()const{auto view=minimap_.lock();return view&&view->Presented();}
    bool HudVisible()const{auto view=hud_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateWorldMap()override{if(auto view=world_map_.lock())return view;auto view=MakeControlPage("WorldMap",[this]{NotifyHintOrderChanged();CancelPointers();});world_map_=view;return view;}
    std::shared_ptr<portable::ControlPageView> WorldMap()const override{return world_map_.lock();}
    bool WorldMapVisible()const{auto view=world_map_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateSelectDialog()override{if(auto view=choice_.lock())return view;auto view=MakeControlPage("SelectDialog",[this]{NotifyHintOrderChanged();CancelPointers();});choice_=view;return view;}
    std::shared_ptr<portable::ControlPageView> SelectDialog()const override{return choice_.lock();}
    bool ChoiceVisible()const{auto view=choice_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateInnSelector()override{if(auto view=inn_.lock())return view;auto view=MakeControlPage("SettleSelectWindow",[this]{NotifyHintOrderChanged();CancelPointers();});inn_=view;return view;}
    std::shared_ptr<portable::ControlPageView> InnSelector()const override{return inn_.lock();}
    bool InnVisible()const{auto view=inn_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateTrade()override{if(auto view=trade_.lock())return view;auto view=MakeControlPage("TradeWindow",[this]{NotifyHintOrderChanged();CancelPointers();});trade_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Trade()const override{return trade_.lock();}
    bool TradeVisible()const{auto view=trade_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateMission()override{if(auto view=mission_.lock())return view;auto view=MakeControlPage("MissionWindow",[this]{NotifyHintOrderChanged();CancelPointers();});mission_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Mission()const override{return mission_.lock();}
    bool MissionVisible()const{auto view=mission_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateMagic()override{if(auto view=magic_.lock())return view;auto view=MakeControlPage("magicWindow",[this]{NotifyHintOrderChanged();CancelPointers();});magic_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Magic()const override{return magic_.lock();}
    bool MagicVisible()const{auto view=magic_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::InventoryPageView> CreateEquipment()override{if(auto view=equipment_.lock())return view;auto view=CreateEquipmentView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();},[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});equipment_=view;return view;}
    std::shared_ptr<portable::InventoryPageView> Equipment()const override{return equipment_.lock();}
    bool EquipmentVisible()const{auto view=equipment_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::PropertyView> CreateProperty()override{if(auto view=property_.lock())return view;auto view=CreatePropertyView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();},[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});property_=view;return view;}
    std::shared_ptr<portable::PropertyView> Property()const override{return property_.lock();}
    bool PropertyVisible()const{auto view=property_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::PopupMenuView> CreatePopupMenu()override{if(auto view=popup_.lock())return view;auto view=CreatePopupMenuView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();},[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});popup_=view;return view;}
    std::shared_ptr<portable::PopupMenuView> PopupMenu()const override{return popup_.lock();}
    bool PopupVisible()const{auto view=popup_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::RoleStateView> CreateRoleState()override{if(auto view=role_.lock())return view;auto view=CreateRoleStateView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();});role_=view;return view;}
    std::shared_ptr<portable::RoleStateView> RoleState()const override{return role_.lock();}
    bool RoleVisible()const{auto view=role_.lock();return view&&view->Presented();}
    portable::SystemOverlayView& SystemOverlay()override{if(!overlay_)overlay_=CreateSystemOverlayView(host_.Context(),host_.AssetRoot(),reader_,[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});return *overlay_;}
    bool OverlayVisible()const{return overlay_&&overlay_->Visible();}
    std::shared_ptr<portable::SlotListView> CreateSlotList() override {
        if(auto existing=load_list_.lock())return existing;
        auto view=CreateSlotListView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();},portable::SlotListKind::load,[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});load_list_=view;return view;
    }
    std::shared_ptr<portable::SlotListView> LoadList() const override{return load_list_.lock();}
    bool LoadListVisible() const override{auto view=load_list_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::SlotListView> CreateSaveSlotList() override {
        if(auto existing=save_list_.lock())return existing;
        auto view=CreateSlotListView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();},portable::SlotListKind::save,[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});
        save_list_=view;return view;
    }
    std::shared_ptr<portable::SlotListView> SaveList() const override{return save_list_.lock();}
    bool SaveListVisible() const override{auto view=save_list_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::SystemMenuView> CreateSystemMenu() override{if(auto view=system_menu_.lock())return view;
        auto view=CreateSystemMenuView(host_.Context(),host_.AssetRoot(),reader_,[this]{NotifyHintOrderChanged();CancelPointers();},[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});system_menu_=view;return view;}
    std::shared_ptr<portable::SystemMenuView> SystemMenu()const override{return system_menu_.lock();}
    bool SystemMenuVisible()const override{auto view=system_menu_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::PromptView> TopPrompt() const {
        std::shared_ptr<portable::PromptView> top;
        for(const auto& weak:prompts_)if(const auto view=weak.lock();view && view->Presented() && (!top || view->Order()>top->Order()))top=view;
        return top;
    }
    std::shared_ptr<portable::PromptView> CreatePrompt(portable::PromptKind kind) override {
        std::erase_if(prompts_,[](const auto& view){return view.expired();});
        auto view=CreatePromptView(host_.Context(),host_.AssetRoot(),reader_,kind,[this] {
            NotifyHintOrderChanged();CancelPointers();return ++prompt_order_;
        },[this](SoundEvent event){const auto callback=feedback_;if(callback)callback(event);});prompts_.push_back(view);return view;
    }
    std::uint64_t ActivePromptOrder() const override{const auto top=TopPrompt();return top?top->Order():0;}
    void HandlePromptKey(std::uint32_t scan) override{if(const auto top=TopPrompt())top->Key(scan);}
    void CancelPointers() {
        hud_pointer_=false;hud_capture_.reset();
        if(auto help=help_.lock())help->PointerCancel();
        if(auto action=combat_action_.lock())action->PointerCancel();
        if(auto role=combat_role_.lock())role->PointerCancel();
        if(auto output=combat_output_.lock())output->PointerCancel();
        for(const auto& weak:combat_selectors_)if(auto view=weak.lock())view->PointerCancel();
        if(auto main=combat_main_.lock())main->PointerCancel();
        if(auto ending=combat_ending_.lock())ending->PointerCancel();
        combat_action_pointer_=false;combat_role_pointer_=false;
        if(auto selector=selector_.lock())selector->PointerCancel();
        if(auto property=property_.lock())property->PointerCancel();
        if(auto equipment=equipment_.lock())equipment->PointerCancel();
        if(auto magic=magic_.lock())magic->PointerCancel();
        if(auto mission=mission_.lock())mission->PointerCancel();
        if(auto smith=smith_.lock())smith->PointerCancel();
        if(auto trade=trade_.lock())trade->PointerCancel();
        if(auto inn=inn_.lock())inn->PointerCancel();
        if(auto choice=choice_.lock())choice->PointerCancel();
        if(auto quiz=quiz_.lock())quiz->PointerCancel();
        if(auto cast=cast_.lock())cast->PointerCancel();
        if(auto movie=movie_preview_.lock())movie->PointerCancel();
        if(auto movie=movie_play_.lock())movie->PointerCancel();
        if(auto picture=picture_preview_.lock())picture->PointerCancel();
        if(auto picture=picture_view_.lock())picture->PointerCancel();
        if(auto map=world_map_.lock())map->PointerCancel();
        if(auto hud=hud_.lock())hud->PointerCancel();
        if(auto minimap=minimap_.lock())minimap->PointerCancel();
        if(auto selector=shop_selector_.lock())selector->PointerCancel();
        if(auto popup=popup_.lock())popup->PointerCancel();
        if(auto role=role_.lock())role->PointerCancel();
        overlay_pointer_=false;if(overlay_)overlay_->PointerCancel();
        if(auto view=system_menu_.lock())view->PointerCancel();
        if(auto list=load_list_.lock())list->PointerCancel();
        if(auto list=save_list_.lock())list->PointerCancel();
        if(const auto top=TopPrompt())top->PointerCancel();
        if(visible_&&!settings_menu_suspended_)view_->PointerCancel();
        if(player_settings_)player_settings_->PointerCancel();
        if(introduction_visible_)introduction_->PointerCancel();
        if(TutorialVisible())tutorial_->PointerCancel();
    }
    void NotifyHintOrderChanged() {
        CloseMinimapHint();if(HintVisible() && hint_order_changed_)hint_order_changed_();
        // Pin all owners before callbacks; a notification may close another page.
        std::array<std::shared_ptr<portable::ControlPageView>,6> hints;
        for(unsigned i=0;i<hints.size();++i)hints[i]=combat_hints_[i].lock();
        for(const auto& hint:hints)if(hint&&hint->Presented())hint->OrderChanged();
    }
    void IntroductionEvents() {
        if(!introduction_visible_)return;
        if(introduction_panel_changed_)introduction_panel_changed_(introduction_->PanelVisible());
        if(const auto action=introduction_->TakeAction();action && *action==IntroductionPageAction::close) {
            if(!introduction_close_)throw std::logic_error("native introduction close owner missing");
            const auto close=introduction_close_;close();
        }
    }
    void ResumeMainMenu(){
        view_->ResumeUi();
        view_->SetPictureUnlocked(!picture_unlocked_||picture_unlocked_());
        view_->SetSettingsAvailable(PlayerSettingsAvailable());
    }
    void OpenPlayerSettings(){
        if(!visible_||settings_menu_suspended_||!PlayerSettingsAvailable())return;
        CancelPointers();
        if(!player_settings_)player_settings_=CreatePlayerSettingsView(host_.Context(),host_.AssetRoot());
        const auto current=current_display_settings_();const auto modes=display_modes_();
        view_->SuspendUi();settings_menu_suspended_=true;
        try{player_settings_->Configure(player_monitors_?player_monitors_():std::vector<portable::PlayerMonitor>{},player_options_?player_options_():std::vector<portable::PlayerSettingOption>{});player_settings_->Show(current,modes);}
        catch(...){settings_menu_suspended_=false;ResumeMainMenu();throw;}
    }
    void PlayerSettingsEvents(){
        if(!player_settings_||!settings_menu_suspended_)return;
        if(const auto request=player_settings_->TakeApplyRequest()){
            const auto callback=request_display_settings_;
            try{
                if(!callback)throw std::logic_error("display settings owner is not bound");
                if(request_player_options_)request_player_options_(player_settings_->Options());
                callback(*request); // Queue only. The platform applies after its frame has ended.
            }catch(const std::exception& error){player_settings_->SetApplyResult(false,error.what());}
        }
        if(player_settings_->TakeClose()){
            player_settings_->Hide();settings_menu_suspended_=false;
            if(visible_)ResumeMainMenu();
            elapsed_=0;
        }
    }
    Win32Ui(IDirect3DDevice9* device, std::string assets, const std::string& log,
              std::function<void(int)> command, portable::UiReader reader,
              std::function<bool()> picture_unlocked)
        : host_(device, std::move(assets), log, reader),
          view_(CreateMainMenuView(host_.Context(), host_.AssetRoot())),
          dialog_assets_(reader),dialog_(dialog_assets_,1),reader_(std::move(reader)),
          command_(std::move(command)), picture_unlocked_(std::move(picture_unlocked)) {
        if (!command_) throw std::invalid_argument("native menu command owner missing");
        D3DDEVICE_CREATION_PARAMETERS parameters{};
        if(FAILED(device->GetCreationParameters(&parameters)))throw std::runtime_error("RmlUi game window query failed");
        game_window_=parameters.hFocusWindow;
        draw_overlay_=CreateDrawOverlayView(host_.Context(),host_.AssetRoot(),reader_,[this](const auto& draw){host_.Draw(draw,true);});
        tutorial_state_.generation=hint_state_.generation=1;
        view_->SuspendUi();
    }
    NativeUiControlState QueryControl(std::string_view name) override {
        if(settings_menu_suspended_&&!name.starts_with("PlayerSettings/"))return {};
        // Flush pending visibility and document retirement before navigation.
        host_.Context().Update();
        auto* element=FindNamedControl(name);
        if(!element)return {};
        NativeUiControlState state{true,true};
        for(auto* node=element;node;node=node->GetParentNode()){
            state.visible=state.visible && node->IsVisible();
            state.enabled=state.enabled && !node->IsPseudoClassSet("disabled");
        }
        return state;
    }
    bool ActivateControl(std::string_view name) override {
        const auto state=QueryControl(name);
        if(!state.visible || !state.enabled)return false;
        host_.Context().Update();
        auto* element=FindNamedControl(name);
        if(!element || !game_window_)return false;
        const auto offset=element->GetAbsoluteOffset(Rml::BoxArea::Border);
        const auto size=element->GetBox().GetSize(Rml::BoxArea::Border);
        if(size.x<=0 || size.y<=0)return false;
        const auto dimensions=host_.Context().GetDimensions();
        RECT client{};
        if(!GetClientRect(game_window_,&client) || client.right<=0 || client.bottom<=0)return false;
        const auto source=UiViewport(dimensions.x,dimensions.y).ToSource(offset.x+size.x/2,offset.y+size.y/2);
        const auto client_pixel=UiViewport(client.right,client.bottom).ToPixels(source[0],source[1]);
        const auto x=std::lround(client_pixel[0]),y=std::lround(client_pixel[1]);
        const auto point=static_cast<std::uint32_t>(MAKELPARAM(x,y));
        const auto window=reinterpret_cast<std::uintptr_t>(game_window_);
        (void)ProcessMessage(window,WM_MOUSEMOVE,0,point);
        (void)ProcessMessage(window,WM_LBUTTONDOWN,MK_LBUTTON,point);
        (void)ProcessMessage(window,WM_LBUTTONUP,0,point);
        return true;
    }
    void SetStorySpeedIndicator(unsigned speed) override { story_speed_=speed; }
    void BindPlayerDisplaySettings(
        std::function<portable::PlayerDisplaySettings()> current,
        std::function<std::vector<portable::PlayerDisplayMode>()> modes,
        std::function<void(const portable::PlayerDisplaySettings&)> request)override{
        current_display_settings_=std::move(current);display_modes_=std::move(modes);request_display_settings_=std::move(request);
        if(settings_menu_suspended_&&!PlayerSettingsAvailable()){
            player_settings_->Hide();settings_menu_suspended_=false;
            if(visible_)ResumeMainMenu();
        }else if(visible_&&!settings_menu_suspended_)view_->SetSettingsAvailable(PlayerSettingsAvailable());
    }
    void CompletePlayerDisplaySettings(bool success,std::string_view message,const portable::PlayerDisplaySettings& actual)override{
        if(!PlayerSettingsVisible())return;
        // Borderless mode may normalize the requested size to the desktop.
        // Show the platform's actual accepted state, never a guessed draft.
        if(success){
            if(!display_modes_)throw std::logic_error("display modes owner is not bound");
            player_settings_->Show(actual,display_modes_());
        }
        player_settings_->SetApplyResult(success,message);
    }
    void BindPlayerSettingsOptions(std::function<std::vector<portable::PlayerMonitor>()> monitors,
        std::function<std::vector<portable::PlayerSettingOption>()> options,
        std::function<void(const std::vector<portable::PlayerSettingOption>&)> request)override{
        player_monitors_=std::move(monitors);player_options_=std::move(options);request_player_options_=std::move(request);
    }
    void PrepareDisplayDeviceReset()override{CancelPointers();host_.OnLostDevice();}
    void CompleteDisplayDeviceReset()override{
        host_.OnResetDevice();RECT client{};
        if(game_window_&&GetClientRect(game_window_,&client)&&client.right>0&&client.bottom>0)
            host_.Context().SetDimensions({int(client.right),int(client.bottom)});
    }
    void SetVisible(bool value) override {
        if (value == visible_) return;
        if (value) {
            NotifyHintOrderChanged();
            ResumeMainMenu();
        } else if(settings_menu_suspended_){
            player_settings_->Hide();settings_menu_suspended_=false;
        }else view_->SuspendUi();
        visible_ = value;
        elapsed_ = 0;
    }
    bool Visible() const noexcept override { return visible_; }
    void SetLoadingVisible(bool value) override {
        if (value && !loading_) {
            NotifyHintOrderChanged();
            CancelPointers();
            loading_ = CreateLoadingView(host_.Context(),host_.AssetRoot());
            loading_ready_ = true;
        } else if (!value&&loading_) {
            loading_.reset();
            // Closing a covering document invalidates RmlUi focus/hover. Restore
            // the menu's existing selection after the modal owner is retired.
            if(visible_&&!settings_menu_suspended_)view_->MoveSelection(0);
        }
        progress_ = elapsed_ = 0;
    }
    bool LoadingReady() const noexcept override { return loading_ready_; }
    bool LoadingVisible() const noexcept override { return loading_ != nullptr; }
    void UpdateLoadingProgress(float progress) override {
        if (!loading_ready_) throw std::logic_error("native Loading has not been prepared");
        if (!std::isfinite(progress) || progress < 0 || progress > 1)
            throw std::invalid_argument("invalid native Loading progress");
        progress_ = progress;
    }
    void PrepareDialogue() override {
        if(dialogue_ready_)return;
        dialog_.Prepare();
        dialogue_view_=CreateDialogueView(host_.Context(),host_.AssetRoot(),reader_);
        dialogue_ready_=true;
    }
    bool DialogueReady() const noexcept override {return dialogue_ready_;}
    bool DialogueVisible() const noexcept override {return dialog_.Visible();}
    const portable::DialogServices& Dialogue() const override {return dialog_;}
    void ShowIntroduction(std::span<const IntroductionRecord> records,std::function<void()> close,
                          std::function<void(bool)> panel_changed) override {
        NotifyHintOrderChanged();
        if(introduction_visible_ || !close || !panel_changed)throw std::logic_error("invalid native introduction owner");
        if(!introduction_)introduction_=std::make_unique<IntroductionPage>(CreateIntroductionView(host_.Context(),host_.AssetRoot(),reader_));
        introduction_close_=std::move(close);introduction_panel_changed_=std::move(panel_changed);
        try {
            introduction_->SetIntroductionRecords(records);introduction_->Open();introduction_visible_=true;
            IntroductionEvents();
        }catch(...) {
            // A partially opened document must release its text/font state too.
            // The native owner rolls back its activity stack after this throws.
            introduction_.reset();introduction_visible_=false;
            introduction_panel_changed_={};introduction_close_={};throw;
        }
    }
    void HideIntroduction() override {
        if(!introduction_visible_)return;
        introduction_->Close();introduction_visible_=false;
        if(introduction_panel_changed_)introduction_panel_changed_(false);
        introduction_panel_changed_={};introduction_close_={};
    }
    bool IntroductionVisible() const noexcept override {return introduction_visible_;}
    bool IntroductionPanelVisible() const noexcept override {return introduction_visible_ && introduction_->PanelVisible();}
    std::optional<std::uint32_t> IntroductionRecordId() const override {
        return introduction_visible_?introduction_->SelectedRecordId():std::nullopt;
    }
    portable::TextWindowSnapshot IntroductionSnapshot() const override {
        return introduction_visible_?introduction_->TextSnapshot():portable::TextWindowSnapshot{};
    }
    bool HandleIntroductionKey(std::uint32_t scan) override {
        if(!introduction_visible_)return false;
        const auto result=introduction_->HandleOriginalKey(scan);IntroductionEvents();return result;
    }
    void BindDialogueConfirm(std::function<void()> callback) override {confirm_dialogue_=std::move(callback);}
    void ShowDialogueText(std::string_view text) override {
        NotifyHintOrderChanged();
        PrepareDialogue();dialog_.PresentText(text);dialogue_attached_=true;
        dialogue_view_->SetPresented(true);dialogue_view_->Prepare(dialog_);
    }
    void SetDialoguePortrait(std::string_view name,bool left) override {
        PrepareDialogue();dialog_.PresentPortrait(name,left);
    }
    bool ConfirmDialogue() override {
        const auto view=dialog_.View();return dialog_.Confirm(view.generation,view.id);
    }
    void HideDialogue() override {
        dialog_.ClosePresentation();dialogue_attached_=false;
        if(dialogue_view_)dialogue_view_->Close();
    }
    void SetDialogueAttached(bool attached) override {
        dialogue_attached_=attached;
        if(dialogue_view_)dialogue_view_->SetPresented(attached);
    }
    void PrepareTutorial() override {
        if(tutorial_)return;
        (void)portable::PrepareTutorialLayout(dialog_assets_);
        tutorial_=CreateTextWindowView(host_.Context(),host_.AssetRoot(),reader_,[this](auto generation,auto id) {
            if(!tutorial_state_.visible || generation!=tutorial_state_.generation || id!=tutorial_state_.id)return false;
            CloseTutorial();return true;
        });
    }
    bool TutorialReady() const noexcept override{return tutorial_!=nullptr;}
    std::shared_ptr<portable::PoetryView> CreatePoetry(unsigned index)override{auto view=CreatePoetryView(host_.Context(),host_.AssetRoot(),index);poetry_=view;return view;}
    std::shared_ptr<portable::ControlPageView> CreateTemperature()override{if(auto v=temperature_.lock())return v;auto v=MakeControlPage("TemperatureWindow",{},RootSizing::source_maximum);temperature_=v;return v;}
    std::shared_ptr<portable::ControlPageView> CreateQuickCombat()override{if(auto v=quick_combat_.lock())return v;auto v=MakeControlPage("quickCombat",{},RootSizing::source_maximum);quick_combat_=v;return v;}
    std::shared_ptr<portable::ControlPageView> CreateStatusWindow(bool repeat)override{const auto i=repeat?1u:0u;auto& weak=status_windows_[i];if(auto v=weak.lock())return v;auto v=MakeControlPage(repeat?"RepeatGameWindow":"ClickGameWindow",[this,i]{++status_revisions_[i];},RootSizing::source_maximum);weak=v;return v;}
    void ShowTutorialText(std::string_view text,std::uint32_t key) override {
        NotifyHintOrderChanged();CancelPointers();PrepareTutorial();
        const auto presentation=portable::PrepareTutorialPresentation(dialog_assets_,text);
        ++tutorial_state_.id;++tutorial_state_.revision;tutorial_state_.visible=true;
        tutorial_state_.key=key;tutorial_state_.source=text;
        try{tutorial_->Prepare(tutorial_state_,presentation);}
        catch(...){CloseTutorial();throw;}
    }
    bool TutorialVisible() const noexcept override{return tutorial_state_.visible;}
    void CloseTutorial() override {
        if(tutorial_)tutorial_->Close();tutorial_state_.visible=false;++tutorial_state_.revision;
    }
    void ScrollTutorial(float delta) override {if(TutorialVisible())tutorial_->Scroll(delta);}
    portable::TextWindowSnapshot TutorialSnapshot() const override {
        return TutorialVisible()?tutorial_->Snapshot():portable::TextWindowSnapshot{};
    }
    void ShowMinimapHintText(std::string_view text,float x,float y)override{
        if(!minimap_hint_)minimap_hint_=CreateTextWindowView(host_.Context(),host_.AssetRoot(),reader_,[](auto,auto){return false;});
        if(HintVisible()&&hint_order_changed_)hint_order_changed_();
        const auto p=portable::PrepareHintPresentation(dialog_assets_,text,x,y,"minimaphintWindow");
        ++minimap_hint_state_.id;++minimap_hint_state_.revision;minimap_hint_state_.visible=true;minimap_hint_state_.source=text;
        try{minimap_hint_->Prepare(minimap_hint_state_,p);}catch(...){CloseMinimapHint();throw;}
    }
    void CloseMinimapHint()override{if(minimap_hint_)minimap_hint_->Close();minimap_hint_state_.visible=false;++minimap_hint_state_.revision;}
    bool MinimapHintVisible()const noexcept override{return minimap_hint_state_.visible;}
    portable::TextWindowSnapshot MinimapHintSnapshot()const override{return MinimapHintVisible()?minimap_hint_->Snapshot():portable::TextWindowSnapshot{};}
    void PrepareHint() override {
        if(hint_)return;
        (void)portable::PrepareHintLayout(dialog_assets_);
        hint_=CreateTextWindowView(host_.Context(),host_.AssetRoot(),reader_,[](auto,auto){return false;});
    }
    bool HintReady() const noexcept override{return hint_!=nullptr;}
    void ShowHintText(std::string_view text,float x,float y) override {
        PrepareHint();const auto presentation=portable::PrepareHintPresentation(dialog_assets_,text,x,y);
        ++hint_state_.id;++hint_state_.revision;hint_state_.visible=true;hint_state_.source=text;
        try{hint_->Prepare(hint_state_,presentation);}catch(...){CloseHint();throw;}
    }
    bool HintVisible() const noexcept override{return hint_state_.visible;}
    void CloseHint() override {if(hint_)hint_->Close();hint_state_.visible=false;++hint_state_.revision;}
    portable::TextWindowSnapshot HintSnapshot() const override {return HintVisible()?hint_->Snapshot():portable::TextWindowSnapshot{};}
    void BindHintOrderChanged(std::function<void()> callback) override{hint_order_changed_=std::move(callback);}
    std::shared_ptr<portable::ControlPageView> CreateJumpHintProgress()override{if(auto view=jump_progress_.lock())return view;auto view=MakeControlPage("JumpHintWindow",{},RootSizing::source_maximum);jump_progress_=view;return view;}
    std::shared_ptr<portable::ControlPageView> JumpHintProgress()const override{return jump_progress_.lock();}
    bool JumpHintProgressVisible()const{auto view=jump_progress_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreatePuzzle()override{if(auto view=puzzle_.lock())return view;auto view=MakeControlPage("PuzzleWindow",{},RootSizing::source_maximum);puzzle_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Puzzle()const override{return puzzle_.lock();}
    std::shared_ptr<portable::ControlPageView> CreateJigsaw()override{if(auto view=jigsaw_.lock())return view;auto view=MakeControlPage("jigsawWindow",{},RootSizing::source_maximum);jigsaw_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Jigsaw()const override{return jigsaw_.lock();}
    std::shared_ptr<portable::ControlPageView> CreateQuiz() override {if(auto view=quiz_.lock())return view;auto view=MakeControlPage("PalTestWindow",[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);quiz_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Quiz() const override {return quiz_.lock();}
    bool QuizVisible() const {const auto view=quiz_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateCast() override {if(auto view=cast_.lock())return view;auto view=MakeControlPage("CastWindow",[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);cast_=view;return view;}
    std::shared_ptr<portable::ControlPageView> Cast() const override {return cast_.lock();}
    bool CastVisible() const {const auto view=cast_.lock();return view&&view->Presented();}
    std::shared_ptr<portable::ControlPageView> CreateMoviePreview() override {if(auto view=movie_preview_.lock())return view;auto view=MakeControlPage("moviePreviewWindow",[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);movie_preview_=view;return view;}
    std::shared_ptr<portable::ControlPageView> MoviePreview() const override {return movie_preview_.lock();}
    std::shared_ptr<portable::ControlPageView> CreateMoviePlay() override {if(auto view=movie_play_.lock())return view;auto view=MakeControlPage("MoviePlayWindow",[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);movie_play_=view;return view;}
    std::shared_ptr<portable::ControlPageView> MoviePlay() const override {return movie_play_.lock();}
    std::shared_ptr<portable::ControlPageView> ActiveMovie() const {if(auto view=movie_play_.lock();view&&view->Presented())return view;if(auto view=movie_preview_.lock();view&&view->Presented())return view;return {};}
    bool MovieVisible() const {return bool(ActiveMovie());}
    std::shared_ptr<portable::ControlPageView> CreatePicturePreview()override{if(auto view=picture_preview_.lock())return view;auto view=MakeControlPage("picturePreviewWindow",[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);picture_preview_=view;return view;}
    std::shared_ptr<portable::ControlPageView> PicturePreview()const override{return picture_preview_.lock();}
    std::shared_ptr<portable::ControlPageView> CreatePictureView()override{if(auto view=picture_view_.lock())return view;auto view=MakeControlPage("PictureViewWindow",[this]{NotifyHintOrderChanged();CancelPointers();},RootSizing::source_maximum);picture_view_=view;return view;}
    std::shared_ptr<portable::ControlPageView> PictureView()const override{return picture_view_.lock();}
    std::shared_ptr<portable::ControlPageView> ActivePicture()const{if(auto view=picture_view_.lock();view&&view->Presented())return view;if(auto view=picture_preview_.lock();view&&view->Presented())return view;return {};}
    bool PictureVisible()const{return bool(ActivePicture());}
    std::shared_ptr<portable::ControlPageView> ActivePuzzle()const{if(auto view=jigsaw_.lock();view&&view->Presented())return view;if(auto view=puzzle_.lock();view&&view->Presented())return view;return {};}
    bool PuzzleVisible()const{return bool(ActivePuzzle());}
    std::shared_ptr<portable::DrawOverlayView> CreateDrawOverlayBatch()override{return CreateDrawOverlayView(host_.Context(),host_.AssetRoot(),reader_,[this](const auto& draw){host_.Draw(draw,true);});}
    std::shared_ptr<portable::DrawOverlayView> CreatePersistentDrawOverlayBatch()override{auto view=CreateDrawOverlayBatch();persistent_overlays_.push_back({view,false});return view;}
    std::shared_ptr<portable::DrawOverlayView> DrawOverlay()const noexcept override{return draw_overlay_;}
    void AdvanceTime(float elapsed) override {
        if (!std::isfinite(elapsed) || elapsed < 0)
            throw std::invalid_argument("invalid native menu time");
        if (QuickCombatVisible() || ActiveStatusWindow() || TemperatureVisible() || PoetryVisible() || visible_ || QuizVisible() || CastVisible() || MovieVisible() || PictureVisible() || PuzzleVisible() || JumpHintProgressVisible() || CombatEndingVisible() || CombatHintsVisible() || loading_ || introduction_visible_ || TutorialVisible() || HintVisible() || MinimapHintVisible() || LoadListVisible() || SaveListVisible() || SystemMenuVisible() || OverlayVisible() || HudVisible() || MinimapVisible() || HelpVisible() || CombatMainVisible() || CombatRoleVisible() || CombatEventOutputVisible() || CombatSelectorVisible() || CombatActionVisible() || WorldMapVisible() || ChoiceVisible() || InnVisible() || TradeVisible() || SmithVisible() || ShopSelectorVisible() || MissionVisible() || MagicVisible() || EquipmentVisible() || PropertyVisible() || RoleVisible() || SelectorVisible() || PopupVisible() || ActivePromptOrder()) elapsed_ += elapsed;
        else if(dialogue_attached_ && DialogueVisible())elapsed_+=elapsed;
        if(dialogue_attached_ && DialogueVisible())dialog_.Advance(elapsed);
    }
    void Render() override {
        if (!QuickCombatVisible() && !ActiveStatusWindow() && !TemperatureVisible() && !PoetryVisible() && !PersistentOverlayVisible() && !visible_ && !QuizVisible() && !CastVisible() && !MovieVisible() && !PictureVisible() && !PuzzleVisible() && !JumpHintProgressVisible() && !CombatHintsVisible() && !loading_ && !introduction_visible_ && !TutorialVisible() && !HintVisible() && !MinimapHintVisible() && !LoadListVisible() && !SaveListVisible() && !SystemMenuVisible() && !OverlayVisible() && !HudVisible() && !MinimapVisible() && !HelpVisible() && !CombatActionVisible() && !CombatMainVisible() && !CombatRoleVisible() && !CombatEventOutputVisible() && !CombatSelectorVisible() && !CombatEndingVisible() && !WorldMapVisible() && !ChoiceVisible() && !InnVisible() && !TradeVisible() && !SmithVisible() && !ShopSelectorVisible() && !MissionVisible() && !MagicVisible() && !EquipmentVisible() && !PropertyVisible() && !RoleVisible() && !SelectorVisible() && !PopupVisible() && !ActivePromptOrder() && !(dialogue_attached_ && DialogueVisible())) return;
        host_.Draw([&] {
            const auto elapsed=std::exchange(elapsed_, 0.f);
            if(QuizVisible())quiz_.lock()->Update(elapsed);
            if(CastVisible())cast_.lock()->Update(elapsed);
            if(MovieVisible())ActiveMovie()->Update(elapsed);
            if(PictureVisible())ActivePicture()->Update(elapsed);
            if(PuzzleVisible())ActivePuzzle()->Update(elapsed);
            if(SelectorVisible())selector_.lock()->Update(elapsed);
            if(PropertyVisible())property_.lock()->Update(elapsed);
            if(EquipmentVisible())equipment_.lock()->Update(elapsed);
            if(MagicVisible())magic_.lock()->Update(elapsed);
            if(MissionVisible())mission_.lock()->Update(elapsed);
            if(SmithVisible())smith_.lock()->Update(elapsed);
            if(TradeVisible())trade_.lock()->Update(elapsed);
            if(InnVisible())inn_.lock()->Update(elapsed);
            if(ChoiceVisible())choice_.lock()->Update(elapsed);
            if(WorldMapVisible())world_map_.lock()->Update(elapsed);
            if(HudVisible())hud_.lock()->Update(elapsed);
            if(auto v=temperature_.lock();v&&v->Presented())v->Update(elapsed);
            if(QuickCombatVisible())quick_combat_.lock()->Update(elapsed);
            if(auto v=ActiveStatusWindow())v->Update(elapsed);
            if(MinimapVisible())minimap_.lock()->Update(elapsed);
            if(HelpVisible())help_.lock()->Update(elapsed);
            if(CombatRoleVisible())combat_role_.lock()->Update(elapsed);
            if(CombatEventOutputVisible())combat_output_.lock()->Update(elapsed);
            if(auto selector=ActiveCombatSelector())selector->Update(elapsed);
            if(CombatActionVisible())combat_action_.lock()->Update(elapsed);
            if(CombatMainVisible())combat_main_.lock()->Update(elapsed);
            if(CombatEndingVisible())combat_ending_.lock()->Update(elapsed);
            for(const auto& weak:combat_hints_)if(auto hint=weak.lock();hint&&hint->Presented())hint->Update(elapsed);
            if(ShopSelectorVisible())shop_selector_.lock()->Update(elapsed);
            if(overlay_)overlay_->Update(elapsed);
            if(HintVisible())hint_->Update(elapsed);
            if(MinimapHintVisible())minimap_hint_->Update(elapsed);
            if (loading_) loading_->Draw(progress_,elapsed);
            else if(PlayerSettingsVisible())player_settings_->Draw(elapsed);
            else if(PoetryVisible())poetry_.lock()->Draw(elapsed);
            else if(const auto prompt=TopPrompt())prompt->Draw(elapsed);
            else if(CastVisible())cast_.lock()->Draw(0);
            else if(MovieVisible())ActiveMovie()->Draw(0);
            else if(PictureVisible())ActivePicture()->Draw(0);
            else if(PuzzleVisible())ActivePuzzle()->Draw(0);
            else if(PopupVisible())popup_.lock()->Draw(elapsed);
            else if(SelectorVisible())selector_.lock()->Draw(0);
            else if(TutorialVisible())tutorial_->Draw(elapsed);
            else if(QuizVisible())quiz_.lock()->Draw(0);
            else if(WorldMapVisible())world_map_.lock()->Draw(0);
            else if(ChoiceVisible())choice_.lock()->Draw(0);
            else if(InnVisible())inn_.lock()->Draw(0);
            else if(ShopSelectorVisible())shop_selector_.lock()->Draw(0);
            else if(TradeVisible())trade_.lock()->Draw(0);
            else if(SmithVisible())smith_.lock()->Draw(0);
            else if(MissionVisible())mission_.lock()->Draw(0);
            else if(MagicVisible())magic_.lock()->Draw(0);
            else if(EquipmentVisible())equipment_.lock()->Draw(0);
            else if(PropertyVisible())property_.lock()->Draw(0);
            else if(RoleVisible())role_.lock()->Draw(elapsed);
            else if(HelpVisible())help_.lock()->Draw(0);
            else if(auto selector=ActiveCombatSelector())selector->Draw(0);
            else if(CombatEndingVisible())combat_ending_.lock()->Draw(0);
            else if(QuickCombatVisible())quick_combat_.lock()->Draw(0);
            else if(CombatMainVisible()||CombatActionVisible()||CombatRoleVisible()||CombatEventOutputVisible()){if(CombatMainVisible())combat_main_.lock()->Draw(0);if(CombatRoleVisible())combat_role_.lock()->Draw(0);if(CombatActionVisible())combat_action_.lock()->Draw(0);if(CombatEventOutputVisible())combat_output_.lock()->Draw(0);}
            else if(HudVisible()||MinimapVisible()){if(HudVisible())hud_.lock()->Draw(0);if(MinimapVisible())minimap_.lock()->Draw(0);}
            else if(SystemMenuVisible())system_menu_.lock()->Draw(elapsed);
            else if(SaveListVisible())save_list_.lock()->Draw(elapsed);
            else if(LoadListVisible())load_list_.lock()->Draw(elapsed);
            else if(introduction_visible_)introduction_->Draw(elapsed);
            else if(visible_)view_->Draw(elapsed);
            else if(dialogue_attached_ && DialogueVisible())dialogue_view_->Draw(dialog_,elapsed);
            else if(JumpHintProgressVisible())jump_progress_.lock()->Draw(0);
            else host_.Context().Render();
        });
        PlayerSettingsEvents();
        if(story_speed_>1u){
            if(!speed_overlay_)speed_overlay_=CreateDrawOverlayView(host_.Context(),host_.AssetRoot(),reader_,[this](const auto& draw){host_.Draw(draw,true);});
            const auto size=host_.Context().GetDimensions();
            const UiViewport viewport(size.x,size.y);
            const auto scale=viewport.Scale();
            const auto top_left=viewport.ToPixels(304,15),bottom_right=viewport.ToPixels(544,51);
            speed_overlay_->Clear();
            const auto text=std::string(reinterpret_cast<const char*>(u8"剧情快进 ×"))+std::to_string(story_speed_);
            speed_overlay_->Text("systemBold",text,{top_left[0],top_left[1],bottom_right[0],bottom_right[1]},{0,0,float(size.x),float(size.y)},1,scale);
            speed_overlay_->Render();
        }
        for(auto it=persistent_overlays_.begin();it!=persistent_overlays_.end();){
            const auto view=it->view.lock();if(!view){it=persistent_overlays_.erase(it);continue;}
            if(view->Pending()){
                view->Render();
                if(!it->observed){std::cout<<"Native persistent UI overlay: rendered="<<view->Pending()<<'\n';it->observed=true;}
            }
            ++it;
        }
    }
    bool ProcessMessage(std::uintptr_t window, std::uint32_t message,
                        std::uint32_t wparam, std::uint32_t lparam) override {
        // Existing native global services own screenshot/timer hotkeys.
        if (message==WM_KEYDOWN && (wparam==VK_F8 || wparam==VK_F9)) return false;
        // Cancel captured gestures before a modal page can consume focus loss.
        if(message==WM_KILLFOCUS){
            if(auto owner=combat_ending_capture_.lock())owner->PointerCancel();
            if(auto owner=combat_selector_capture_.lock())owner->PointerCancel();
            if(auto owner=hud_capture_.lock())owner->PointerCancel();
            if(auto owner=status_pointer_owner_.lock())owner->PointerCancel();
            if(auto page=combat_main_.lock())page->PointerCancel();
            if(auto page=combat_role_.lock())page->PointerCancel();
            if(auto page=combat_action_.lock())page->PointerCancel();
            if(auto page=combat_output_.lock())page->PointerCancel();
            combat_ending_capture_.reset();
            combat_selector_capture_.reset();
            hud_capture_.reset();
            status_pointer_owner_.reset();
            status_key_owner_.reset();
            combat_ending_pointer_=combat_selector_pointer_=false;
            combat_main_pointer_=combat_role_pointer_=combat_action_pointer_=combat_output_pointer_=false;
            hud_pointer_=status_pointer_=false;
            status_key_=combat_output_keyup_=0;
        }
        // Loading owns no gameplay input; never click through to a retained menu.
        if (loading_) return true;
        if(settings_menu_suspended_){
            if(!PlayerSettingsVisible()){PlayerSettingsEvents();return true;}
            switch(message){
            case WM_KEYDOWN:
                if(wparam==VK_UP)player_settings_->Key(portable::PlayerSettingsKey::previous);
                else if(wparam==VK_PRIOR)player_settings_->Key(portable::PlayerSettingsKey::tab_previous);
                else if(wparam==VK_NEXT||wparam==VK_TAB)player_settings_->Key(portable::PlayerSettingsKey::tab_next);
                else if(wparam==VK_DOWN)player_settings_->Key(portable::PlayerSettingsKey::next);
                else if(wparam==VK_LEFT)player_settings_->Key(portable::PlayerSettingsKey::decrease);
                else if(wparam==VK_RIGHT)player_settings_->Key(portable::PlayerSettingsKey::increase);
                else if((wparam==VK_RETURN||wparam==VK_SPACE)&&!(lparam&(1u<<30)))player_settings_->Key(portable::PlayerSettingsKey::activate);
                else if(wparam==VK_ESCAPE&&!(lparam&(1u<<30)))player_settings_->Key(portable::PlayerSettingsKey::close);
                break;
            case WM_MOUSEMOVE:case WM_LBUTTONDOWN:case WM_LBUTTONUP:{
                RECT client{};
                if(GetClientRect(reinterpret_cast<HWND>(window),&client)&&client.right>0&&client.bottom>0){
                    const auto source=UiViewport(client.right,client.bottom).ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));
                    player_settings_->PointerMove(source[0],source[1]);
                    if(message==WM_LBUTTONDOWN)player_settings_->PointerDown();
                    else if(message==WM_LBUTTONUP)player_settings_->PointerUp();
                }break;
            }
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:player_settings_->PointerCancel();break;
            default:break;
            }
            PlayerSettingsEvents();return true;
        }
        if(status_key_&&message==WM_KEYUP&&wparam==status_key_){
            const auto owner=status_key_owner_.lock();status_key_=0;status_key_owner_.reset();
            if(owner&&owner==status_windows_[0].lock()&&owner->Presented()&&status_key_revision_==status_revisions_[0])owner->Key((lparam>>16)&255u);
            return true;
        }
        if(status_key_&&message==WM_KEYDOWN&&wparam==status_key_){if(lparam&(1u<<30))return true;status_key_=0;status_key_owner_.reset();}
        if(status_key_&&message==WM_CHAR)return true;
        if(status_pointer_&&message==WM_LBUTTONDOWN){if(auto owner=status_pointer_owner_.lock())owner->PointerCancel();status_pointer_=false;status_pointer_owner_.reset();}
        if(status_pointer_&&message==WM_LBUTTONUP){
            const auto owner=status_pointer_owner_.lock();status_pointer_=false;status_pointer_owner_.reset();
            if(owner&&owner->Presented()){
                RECT r{};if(GetClientRect(reinterpret_cast<HWND>(window),&r)&&r.right>0&&r.bottom>0){const auto source=UiViewport(r.right,r.bottom).ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));owner->PointerMove(source[0],source[1]);owner->PointerUp();}
            }return true;
        }
        if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED){if(auto owner=status_pointer_owner_.lock())owner->PointerCancel();status_pointer_owner_.reset();status_key_owner_.reset();}
        if(auto v=ActiveStatusWindow()){
            if(message==WM_KEYDOWN){status_key_=wparam;status_key_owner_=v;status_key_revision_=status_revisions_[v==status_windows_[1].lock()?1u:0u];if(v==status_windows_[1].lock())v->Key((lparam>>16)&255u);return true;}
            if(message==WM_KEYUP||message==WM_CHAR||message==WM_RBUTTONDOWN||message==WM_RBUTTONUP||message==WM_MOUSEWHEEL)return true;
            if(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN){RECT r{};if(GetClientRect(reinterpret_cast<HWND>(window),&r)&&r.right>0&&r.bottom>0){const auto source=UiViewport(r.right,r.bottom).ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));v->PointerMove(source[0],source[1]);if(message==WM_LBUTTONDOWN){status_pointer_=true;status_pointer_owner_=v;v->PointerDown();}}return true;}
        }
        if(combat_ending_pointer_&&message==WM_LBUTTONDOWN){if(const auto owner=combat_ending_capture_.lock())owner->PointerCancel();combat_ending_pointer_=false;combat_ending_capture_.reset();}
        if(combat_ending_pointer_&&message==WM_LBUTTONUP){const auto owner=combat_ending_capture_.lock();combat_ending_pointer_=false;combat_ending_capture_.reset();if(owner&&owner->Presented())owner->PointerUp();return true;}

        if(combat_selector_pointer_){const auto owner=combat_selector_capture_.lock();if(!owner||!owner->Presented()){
            if(message==WM_LBUTTONUP){combat_selector_pointer_=false;combat_selector_capture_.reset();return true;}
            if(message==WM_LBUTTONDOWN){combat_selector_pointer_=false;combat_selector_capture_.reset();}
        }}
        if(combat_output_keyup_&&(message==WM_CHAR||((message==WM_KEYUP||message==WM_KEYDOWN)&&wparam==combat_output_keyup_))){if(message==WM_KEYUP)combat_output_keyup_=0;return true;}
        if(combat_main_pointer_){const auto main=combat_main_.lock();if(!main||!main->Presented()){if(message==WM_LBUTTONUP){combat_main_pointer_=false;return true;}if(message==WM_LBUTTONDOWN)combat_main_pointer_=false;}}
        if(combat_action_pointer_){
            const auto action=combat_action_.lock();
            if(!action||!action->Presented()||!action->IsVisible("StaticControlPanel",true)){
                if(message==WM_LBUTTONUP){combat_action_pointer_=false;return true;}
                if(message==WM_LBUTTONDOWN)combat_action_pointer_=false;
            }
        }
        // A script can hide the nonmodal HUD while the pointer is held. Its
        // view cancels the gesture, but the pending up must not confirm dialogue
        // or reach scene input after that ownership change.
        const auto hud_capture=hud_capture_.lock();
        if(hud_pointer_&&(!hud_capture||!hud_capture->Presented())){
            if(message==WM_LBUTTONUP){hud_pointer_=false;hud_capture_.reset();return true;}
            if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED)hud_pointer_=false;
        }
        if(const auto prompt=TopPrompt()) {
            if(message==WM_KEYDOWN || message==WM_KEYUP || message==WM_CHAR)return false;
            RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds) || bounds.right<=0 || bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto pointer=[&]{const auto source=viewport.ToSource(static_cast<short>(LOWORD(lparam)),static_cast<short>(HIWORD(lparam)));prompt->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:pointer();break;case WM_LBUTTONDOWN:pointer();prompt->PointerDown();break;
            case WM_LBUTTONUP:pointer();prompt->PointerUp();break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:prompt->PointerCancel();break;default:break;}
            return true;
        }
        if(PopupVisible()) {
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto popup=popup_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));popup->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();popup->PointerDown();break;case WM_LBUTTONUP:move();popup->PointerUp();break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:popup->PointerCancel();break;default:break;}return true;
        }
        if(SelectorVisible()) {
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto view=selector_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));view->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();view->PointerDown();break;case WM_LBUTTONUP:move();view->PointerUp();break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:view->PointerCancel(message==WM_CANCELMODE);break;default:break;}return true;
        }
        if(TutorialVisible()) {
            if(message==WM_KEYDOWN || message==WM_KEYUP || message==WM_CHAR)return false;
            RECT bounds{};
            if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds) || bounds.right<=0 || bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto pointer=[&] {
                const auto source=viewport.ToSource(static_cast<short>(LOWORD(lparam)),static_cast<short>(HIWORD(lparam)));
                tutorial_->PointerMove(source[0],source[1]);
            };
            switch(message) {
            case WM_MOUSEMOVE:pointer();break;
            case WM_LBUTTONDOWN:pointer();tutorial_->PointerDown();break;
            case WM_LBUTTONUP:pointer();tutorial_->PointerUp();break;
            case WM_MOUSEWHEEL:ScrollTutorial(-static_cast<short>(HIWORD(wparam))/120.f*std::max(1.f,TutorialSnapshot().viewport_height/10));break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:tutorial_->PointerCancel();break;
            default:break;
            }
            return true;
        }
        if(auto ending=combat_ending_.lock();ending&&ending->Presented()){
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));ending->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();return true;
            case WM_LBUTTONDOWN:combat_ending_capture_=ending;combat_ending_pointer_=true;move();ending->PointerDown();return true;
            case WM_RBUTTONDOWN:case WM_RBUTTONUP:case WM_MOUSEWHEEL:return true;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:ending->PointerCancel();return true;default:break;}
        }
        if(auto selector=ActiveCombatSelector()){
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false; // Original activity facet owns scan codes.
            RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            POINT point{short(LOWORD(lparam)),short(HIWORD(lparam))};if(message==WM_MOUSEWHEEL&&!ScreenToClient(reinterpret_cast<HWND>(window),&point))return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(point.x,point.y);selector->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();return true;
            case WM_LBUTTONDOWN:combat_selector_capture_=selector;combat_selector_pointer_=true;move();selector->PointerDown();return true;
            case WM_LBUTTONUP:if(combat_selector_pointer_){const auto owner=combat_selector_capture_.lock();combat_selector_pointer_=false;combat_selector_capture_.reset();if(owner==selector){move();selector->PointerUp();}}return true;
            case WM_RBUTTONUP:move();selector->PointerContext();return true;case WM_RBUTTONDOWN:return true;
            case WM_MOUSEWHEEL:move();selector->Scroll(-short(HIWORD(wparam))/120.f*16.f);return true;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:selector->PointerCancel();combat_selector_pointer_=false;combat_selector_capture_.reset();return true;default:break;}
        }
        if(combat_output_pointer_){const auto output=combat_output_.lock();if(!output||!output->Presented()){if(message==WM_LBUTTONUP){combat_output_pointer_=false;return true;}if(message==WM_LBUTTONDOWN)combat_output_pointer_=false;}}
        if(auto output=combat_output_.lock()){
            if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED){output->PointerCancel();combat_output_pointer_=false;}
            if(CombatEventOutputVisible()){
                if(message==WM_KEYDOWN){output->Key((lparam>>16)&255u);if(!output->Presented())combat_output_keyup_=unsigned(wparam);return true;}
                if(message==WM_KEYUP||message==WM_CHAR)return true;
                if(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP||message==WM_MOUSEWHEEL){
                    RECT bounds{};if(GetClientRect(reinterpret_cast<HWND>(window),&bounds)&&bounds.right>0&&bounds.bottom>0){
                        const UiViewport viewport(bounds.right,bounds.bottom);
                        POINT point{short(LOWORD(lparam)),short(HIWORD(lparam))};
                        if(message==WM_MOUSEWHEEL&&!ScreenToClient(reinterpret_cast<HWND>(window),&point))return false;
                        const auto source=viewport.ToSource(point.x,point.y);const auto x=source[0],y=source[1];
                        const bool hit=!output->HitControl(x,y).empty();
                        if(message==WM_LBUTTONDOWN&&hit){combat_output_pointer_=true;output->PointerMove(x,y);output->PointerDown();return true;}
                        if(message==WM_LBUTTONUP&&combat_output_pointer_){combat_output_pointer_=false;output->PointerMove(x,y);output->PointerUp();return true;}
                        if(message==WM_MOUSEMOVE){output->PointerMove(x,y);if(hit||combat_output_pointer_)return true;}
                        if(message==WM_MOUSEWHEEL&&hit){output->PointerMove(x,y);output->Scroll(short(HIWORD(wparam))/120.f);return true;}
                    }
                }
            }
        }
        if(combat_role_pointer_){const auto role=combat_role_.lock();if(!role||!role->Presented()){if(message==WM_LBUTTONUP){combat_role_pointer_=false;return true;}if(message==WM_LBUTTONDOWN)combat_role_pointer_=false;}}
        if(auto role=combat_role_.lock()){
            if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED){role->PointerCancel();combat_role_pointer_=false;}
            if(CombatRoleVisible()&&(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)){
                RECT bounds{};if(GetClientRect(reinterpret_cast<HWND>(window),&bounds)&&bounds.right>0&&bounds.bottom>0){
                    const UiViewport viewport(bounds.right,bounds.bottom);
                    const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));const auto x=source[0],y=source[1];
                    const bool hit=!role->HitControl(x,y).empty();
                    if(message==WM_LBUTTONDOWN&&hit){combat_role_pointer_=true;role->PointerMove(x,y);role->PointerDown();return true;}
                    if(message==WM_LBUTTONUP&&combat_role_pointer_){combat_role_pointer_=false;role->PointerMove(x,y);role->PointerUp();return true;}
                    if(message==WM_MOUSEMOVE){role->PointerMove(x,y);if(hit||combat_role_pointer_)return true;}
                }
            }
        }
        if(auto action=combat_action_.lock()){
            if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED)action->PointerCancel();
            if(CombatActionVisible()&&(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)){
                RECT bounds{};if(GetClientRect(reinterpret_cast<HWND>(window),&bounds)&&bounds.right>0&&bounds.bottom>0){
                    const UiViewport viewport(bounds.right,bounds.bottom);
                    const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));const auto x=source[0],y=source[1];
                    const bool hit=!action->HitControl(x,y).empty();
                    if(message==WM_LBUTTONDOWN&&hit){combat_action_pointer_=true;action->PointerMove(x,y);action->PointerDown();return true;}
                    if(message==WM_LBUTTONUP&&combat_action_pointer_){combat_action_pointer_=false;action->PointerMove(x,y);action->PointerUp();return true;}
                    if(message==WM_MOUSEMOVE){action->PointerMove(x,y);if(hit||combat_action_pointer_)return true;}
                }
            }
        }
        if(QuizVisible()||CastVisible()||MovieVisible()||PictureVisible()||PuzzleVisible()||HelpVisible()||WorldMapVisible()||ChoiceVisible()||InnVisible()){
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto view=QuizVisible()?quiz_.lock():CastVisible()?cast_.lock():MovieVisible()?ActiveMovie():PictureVisible()?ActivePicture():PuzzleVisible()?ActivePuzzle():HelpVisible()?help_.lock():WorldMapVisible()?world_map_.lock():ChoiceVisible()?choice_.lock():inn_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));view->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();view->PointerDown();break;case WM_LBUTTONUP:move();view->PointerUp();break;
            case WM_MOUSEWHEEL:view->Scroll(-short(HIWORD(wparam))/120.f*16.f);break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:view->PointerCancel();break;default:break;}return true;
        }
        if(overlay_){
            if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED){overlay_pointer_=false;overlay_->PointerCancel(message==WM_CANCELMODE);}
            if(OverlayVisible()&&(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)){
                RECT bounds{};if(GetClientRect(reinterpret_cast<HWND>(window),&bounds)&&bounds.right>0&&bounds.bottom>0){
                    const UiViewport viewport(bounds.right,bounds.bottom);
                    const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));const auto x=source[0],y=source[1];
                    // Update masks and hover even when the point passes through the overlay.
                    overlay_->PointerMove(x,y);
                    if(message==WM_LBUTTONDOWN&&overlay_->Hit(x,y)){CancelPointers();overlay_pointer_=true;overlay_->PointerMove(x,y);overlay_->PointerDown();return true;}
                    if(message==WM_LBUTTONUP&&overlay_pointer_){overlay_pointer_=false;overlay_->PointerUp();return true;}
                    // A real up after explicit cancel still reaches the source
                    // release listener without manufacturing another click.
                    if(message==WM_LBUTTONUP&&overlay_->Hit(x,y)){overlay_->PointerUp();return true;}
                    if(message==WM_MOUSEMOVE&&(overlay_pointer_||overlay_->Hit(x,y)))return true;
                }
            }
        }
        if(MagicVisible()||MissionVisible()||SmithVisible()||ShopSelectorVisible()||TradeVisible()) {
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto view=ShopSelectorVisible()?shop_selector_.lock():TradeVisible()?trade_.lock():SmithVisible()?smith_.lock():MissionVisible()?mission_.lock():magic_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));view->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();view->PointerDown();break;case WM_LBUTTONUP:move();view->PointerUp();break;
            case WM_MOUSEWHEEL:view->Scroll(-short(HIWORD(wparam))/120.f*16.f);break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:view->PointerCancel();break;default:break;}return true;
        }
        if(PropertyVisible()||EquipmentVisible()) {
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto view=PropertyVisible()?std::static_pointer_cast<portable::InventoryPageView>(property_.lock()):equipment_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));view->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();view->PointerDown();break;case WM_LBUTTONUP:move();view->PointerUp();break;
            case WM_MOUSEWHEEL:view->Scroll(-short(HIWORD(wparam))/120.f*std::max(1.f,view->Snapshot().page_size/10));break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:view->PointerCancel(message==WM_CANCELMODE);break;default:break;}return true;
        }
        if(RoleVisible()) {
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto view=role_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));view->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();view->PointerDown();break;case WM_LBUTTONUP:move();view->PointerUp();break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:view->PointerCancel();break;default:break;}return true;
        }
        if(SystemMenuVisible()){
            if(message==WM_KEYDOWN||message==WM_KEYUP||message==WM_CHAR)return false;
            const auto view=system_menu_.lock();RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto move=[&]{const auto source=viewport.ToSource(static_cast<short>(LOWORD(lparam)),static_cast<short>(HIWORD(lparam)));view->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:move();break;case WM_LBUTTONDOWN:move();view->PointerDown();break;case WM_LBUTTONUP:move();view->PointerUp();break;
            case WM_MOUSEWHEEL:if(view->Snapshot().storage)view->StorageList()->Scroll(-short(HIWORD(wparam))/120.f*std::max(1.f,view->StorageList()->Snapshot().page_size/10));break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:view->PointerCancel();break;default:break;}return true;
        }
        if(LoadListVisible() || SaveListVisible()) {
            if(message==WM_KEYDOWN || message==WM_KEYUP || message==WM_CHAR)return false;
            const auto list=SaveListVisible()?save_list_.lock():load_list_.lock();RECT bounds{};
            if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto pointer=[&]{const auto source=viewport.ToSource(static_cast<short>(LOWORD(lparam)),static_cast<short>(HIWORD(lparam)));list->PointerMove(source[0],source[1]);};
            switch(message){case WM_MOUSEMOVE:pointer();break;case WM_LBUTTONDOWN:pointer();list->PointerDown();break;
            case WM_LBUTTONUP:pointer();list->PointerUp();break;
            case WM_MOUSEWHEEL:list->Scroll(-static_cast<short>(HIWORD(wparam))/120.f*std::max(1.f,list->Snapshot().page_size/10));break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:list->PointerCancel();break;default:break;}
            return true;
        }
        if(introduction_visible_) {
            if(message==WM_KEYDOWN || message==WM_KEYUP || message==WM_CHAR)return false;
            RECT bounds{};
            if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds) || bounds.right<=0 || bounds.bottom<=0)return false;
            const UiViewport viewport(bounds.right,bounds.bottom);
            const auto pointer=[&] {
                const auto source=viewport.ToSource(static_cast<short>(LOWORD(lparam)),static_cast<short>(HIWORD(lparam)));
                introduction_->PointerMove(source[0],source[1]);
            };
            switch(message) {
            case WM_MOUSEMOVE:pointer();break;
            case WM_LBUTTONDOWN:pointer();introduction_->PointerDown();break;
            case WM_LBUTTONUP:pointer();introduction_->PointerUp();break;
            case WM_MOUSEWHEEL:
                introduction_->Scroll(-static_cast<short>(HIWORD(wparam))/120.f*
                    std::max(1.f,introduction_->TextSnapshot().viewport_height/10));break;
            case WM_KILLFOCUS:case WM_CANCELMODE:case WM_CAPTURECHANGED:introduction_->PointerCancel();break;
            case WM_RBUTTONDOWN:case WM_RBUTTONUP:break;
            default:return false;
            }
            IntroductionEvents();return true;
        }
        if(dialogue_attached_ && DialogueVisible()) {
            if(message==WM_KEYDOWN || message==WM_KEYUP || message==WM_CHAR)return false;
            if(message==WM_LBUTTONUP) {
                RECT bounds{};
                if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds))return false;
                const auto x=static_cast<short>(LOWORD(lparam)),y=static_cast<short>(HIWORD(lparam));
                if(x>=0 && x<bounds.right && y>=0 && y<bounds.bottom) {
                    if(!confirm_dialogue_)throw std::logic_error("native dialogue confirmation owner is not bound");
                    confirm_dialogue_();
                }
            }
            return true;
        }
        if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED){
            const bool owned=std::exchange(hud_pointer_,false);hud_capture_.reset();
            if(auto page=hud_.lock())page->PointerCancel();
            if(auto page=minimap_.lock())page->PointerCancel();
            if(owned)return true;
        }
        if(auto main=combat_main_.lock()){
            if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_CAPTURECHANGED)main->PointerCancel();
            if(CombatMainVisible()&&(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)){
                RECT bounds{};if(!GetClientRect(reinterpret_cast<HWND>(window),&bounds)||bounds.right<=0||bounds.bottom<=0)return false;
                const UiViewport viewport(bounds.right,bounds.bottom);
                const auto source=viewport.ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));main->PointerMove(source[0],source[1]);
                if(message==WM_LBUTTONDOWN){combat_main_pointer_=true;main->PointerDown();}
                else if(message==WM_LBUTTONUP){combat_main_pointer_=false;main->PointerUp();}
                return true;
            }
        }
        if((HudVisible()||MinimapVisible())&&(message==WM_MOUSEMOVE||message==WM_LBUTTONDOWN||message==WM_LBUTTONUP)){
            RECT client{};if(!GetClientRect(reinterpret_cast<HWND>(window),&client)||client.right<=0||client.bottom<=0)return false;
            const auto source=UiViewport(client.right,client.bottom).ToSource(short(LOWORD(lparam)),short(HIWORD(lparam)));
            const auto x=source[0],y=source[1];
            const auto portrait=hud_.lock(),map=minimap_.lock();
            // Both documents clear prior hover; only the page which took down
            // receives up. Transparent HUD canvas continues to the scene.
            for(const auto& page:{portrait,map})if(page&&page->Presented())page->PointerMove(x,y);
            if(hud_pointer_){
                if(const auto page=hud_capture_.lock()){
                    if(message==WM_LBUTTONUP){hud_pointer_=false;hud_capture_.reset();page->PointerUp();}
                    return true;
                }
            }
            for(const auto& page:{map,portrait}){
                if(!page||!page->Presented())continue;
                const auto hit=page->HitControl(x,y);
                const bool actionable=(page==map?(hit=="BtnMinimap"||hit=="BtnSkill"||hit=="BtnMarker"):(hit=="BtnRun"||hit=="BtnSystem"||hit=="BtnHelp"))&&page->IsEnabled(hit)&&page->IsVisible(hit,true);
                if(!actionable)continue;
                if(message==WM_LBUTTONDOWN){hud_pointer_=true;hud_capture_=page;page->PointerDown();return true;}
                if(message==WM_MOUSEMOVE)return true;
            }
        }
        if (!visible_) return false;
        switch (message) {
        case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: {
            RECT rect{};
            if (!GetClientRect(reinterpret_cast<HWND>(window), &rect) ||
                rect.right <= 0 || rect.bottom <= 0) return false;
            const auto source=UiViewport(rect.right,rect.bottom).ToSource(static_cast<short>(LOWORD(lparam)),static_cast<short>(HIWORD(lparam)));
            view_->PointerMove(source[0],source[1]);
            if(message==WM_LBUTTONDOWN)view_->PointerDown();
            else if(message==WM_LBUTTONUP)view_->PointerUp();
            break;
        }
        case WM_KILLFOCUS: case WM_CANCELMODE: case WM_CAPTURECHANGED:
            view_->PointerCancel();view_->SetAlternateMode(false); break;
        case WM_KEYDOWN:
            if(wparam==VK_SHIFT||wparam==VK_LSHIFT||wparam==VK_RSHIFT)view_->SetAlternateMode(true);
            else if (wparam == VK_UP) view_->MoveSelection(-1);
            else if (wparam == VK_DOWN) view_->MoveSelection(1);
            else if (wparam == VK_RETURN && !(lparam & (1u << 30)))
                view_->ActivateSelection();
            break;
        case WM_KEYUP:
            if(wparam==VK_SHIFT||wparam==VK_LSHIFT||wparam==VK_RSHIFT)view_->SetAlternateMode(false);
            break;
        case WM_CHAR: case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        case WM_MOUSEWHEEL: break;
        default: return false;
        }
        // Drain after RmlUi dispatch unwinds so a command can close its document
        // safely, while still being synchronous with the native input message.
        if (const auto action = view_->TakeAction()) {
            if(*action==MainMenuAction::settings)OpenPlayerSettings();
            else command_(static_cast<int>(*action));
            const auto callback=feedback_;if(callback)callback(SoundEvent::Clicked);
        }
        return true;
    }
};
}
std::unique_ptr<INativeUiPresentation> CreateWin32Ui(IDirect3DDevice9* device,
    std::string assets, const std::string& log, std::function<void(int)> command,
    portable::UiReader reader, std::function<bool()> picture_unlocked) {
    return std::make_unique<Win32Ui>(device, std::move(assets), log,
                                       std::move(command), std::move(reader), std::move(picture_unlocked));
}
}
