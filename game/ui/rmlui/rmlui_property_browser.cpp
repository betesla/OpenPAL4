#include "rmlui_property_browser.h"
#include "rmlui_property_targets.h"
#include "property_action_navigation.h"
#include "core/base/game_text_format.h"
#include "core/mods/recruit.h"
#include "core/session/game_session.h"
#include "core/characters/property_window_list.h"
#include "core/characters/property_window_selection.h"
#include "media/audio/sound.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <ostream>
#include <utility>

namespace pal4::sdl_game {
namespace {
constexpr unsigned category_image_id=92;
constexpr std::array categories{"PropCure","Attack","Auxiliary","PropMaterial","PropScenario","NewProp"};
}

struct RmlPropertyBrowser::Impl final : IPropertyWindowListRuntime {
    portable::ChapterHost& host;
    std::shared_ptr<portable::PropertyView> view;
    std::shared_ptr<portable::PopupMenuView> popup;
    RmlPropertyTargets targets;
    SceneRecoveryActions recovery;
    ConfirmDiscard confirm_discard;
    std::optional<std::uint32_t> pending_save_item;
    std::optional<std::uint32_t> action_item;
    PropertyWindowState state;
    std::vector<portable::PropertyRow> rows;
    std::vector<std::string> cells;
    unsigned item_sequence{},category{},action_choice{};
    std::uint64_t generation{};
    int hover{-1};
    bool filling{}, earthball_requested{};

    bool CanUseEarthBall() {
        if(!host.inventory)return false;
        const auto selected=view->HoveredSequence();
        const auto item=selected?host.inventory->FindSequence(*selected):std::nullopt;
        return item && item->id==3067 && host.arena && host.arena->description.earthball;
    }

    Impl(portable::ChapterHost& owner,std::shared_ptr<portable::PropertyView> presentation,
        std::shared_ptr<portable::PopupMenuView> menu,std::shared_ptr<portable::RoleSelectorView> selector,
        SceneRecoveryActions actions,ConfirmDiscard confirm)
        :host(owner),view(std::move(presentation)),popup(std::move(menu)),targets(owner,std::move(selector)),
         recovery(std::move(actions)),confirm_discard(std::move(confirm)) {
        if(!host.inventory || !view || !popup || !recovery.supports || !recovery.apply || !confirm_discard)
            throw std::invalid_argument("Property requires inventory, views and recovery services");
        for(unsigned offset=64;offset<=92;offset+=4)state.Write(offset,offset);
        view->BindInput([this](const portable::InventoryPointerEvent& event){
            if(filling)return;
            using Kind=portable::InventoryPointerEvent::Kind;
            if(event.kind==Kind::category && event.index>=0)Populate(static_cast<unsigned>(event.index));
            else if(event.kind==Kind::hover)Details();
            else if(event.kind==Kind::activate){Details();ShowActions(event.x,event.y);}
            else if(event.kind==Kind::control_activate) {
                if(event.control=="PropertyLeftArrowButton")MoveCategory(-1);
                if(event.control=="PropertyRightArrowButton")MoveCategory(1);
            }
        });
        popup->BindInput([this](std::optional<unsigned> index){
            const auto selected=std::exchange(action_item,{});
            popup->SetPresented(false);
            if(!index || !selected)return;
            const auto item=host.inventory->FindSequence(*selected);
            if(!item || !item->count)return;
            if(*index==1u){AskDiscard(*item);return;}
            if(*index!=0u)return;
            if(mods::recruitment::available(item->id)){
                mods::recruitment::use(host,item->id,item->count);
                Populate(category,item->sequence);return;
            }
            if(item->id==3182)pending_save_item=item->sequence;
            else if(item->id==3067 && CanUseEarthBall())earthball_requested=true;
            else if(RecoverySkill(*item))
                targets.Open([this,sequence=*selected](unsigned target){UseRecovery(sequence,target);});
        },[this](unsigned key){
            if(key==1){action_item.reset();popup->SetPresented(false);}
            else if(key==28)popup->Activate(action_choice);
            else if(key==200u || key==208u){
                const auto other=1u-action_choice;
                if(MovePropertyAction(action_choice,popup->Snapshot().entries.at(other).enabled)==action_choice)return;
                popup->SetHighlighted(action_choice,false);
                action_choice=other;
                popup->SetHighlighted(action_choice,true);
            }
        });
    }
    void AskDiscard(const portable::InventoryRecord& item) {
        if(!PropertyWindowSelection::CanDiscard(item.id,item.category))return;
        const auto& definition=host.property_catalog.at(item.id);
        const auto text=FormatGameTextArgument(host.interaction_text.at(104u),definition.name);
        confirm_discard(text,[this,sequence=item.sequence,request=generation](bool yes){
            if(!yes || generation!=request)return;
            const auto current=host.inventory->FindSequence(sequence);
            if(!current || !current->count || !PropertyWindowSelection::CanDiscard(current->id,current->category))return;
            host.inventory->Remove(current->id,static_cast<std::int32_t>(current->count));
            host.trace<<"Property discarded item="<<current->id<<" count="<<current->count<<std::endl;
            if(host.sound_services)(void)host.sound_services->PlayUiSound("WA07",1u);
            Populate(category);
        });
    }
    std::optional<std::int32_t> RecoverySkill(const portable::InventoryRecord& item) const {
        const auto& definition=host.property_catalog.at(item.id);
        if(!item.count || definition.category!=0 || !definition.attached_skill ||
            (definition.target_type!=1u && definition.target_type!=3u))return {};
        const auto skill=static_cast<std::int32_t>(*definition.attached_skill);
        return recovery.supports(skill)?std::optional{skill}:std::nullopt;
    }
    void UseRecovery(std::uint32_t sequence,unsigned target) {
        const auto item=host.inventory->FindSequence(sequence);
        const auto skill=item?RecoverySkill(*item):std::nullopt;
        if(!skill){targets.Close();return;}
        const bool whole_party=host.property_catalog.at(item->id).target_type==3u;
        if(!recovery.apply(*skill,target,whole_party))return;
        host.inventory->Remove(item->id,1);
        const auto remaining=host.inventory->Count(item->id);
        host.trace<<"Property recovery used item="<<item->id<<" role="<<target
                  <<" whole_party="<<whole_party<<" remaining="<<remaining<<std::endl;
        if(host.sound_services)(void)host.sound_services->PlayUiSound("WD001",1u);
        Populate(category,sequence);
        if(remaining)targets.Refresh();else targets.Close();
    }
    void ShowActions(float x,float y) {
        const auto selected=view->HoveredSequence();
        const auto item=selected?host.inventory->FindSequence(*selected):std::nullopt;
        if(!item || !item->count)return;
        const bool ordinary=RecoverySkill(*item).has_value();
        const bool can_use=item->id==3182 || ordinary || mods::recruitment::available(item->id) || CanUseEarthBall();
        const bool can_discard=PropertyWindowSelection::CanDiscard(item->id,item->category);
        action_item=item->sequence;
        // Never preselect a destructive action.  A disabled Use entry remains
        // the navigation anchor and Activate rejects it until the player moves.
        action_choice=InitialPropertyAction();
        popup->SetEntries({
            {host.interaction_text.at(22u),can_use,can_use},
            {host.interaction_text.at(23u),can_discard,false}});
        const auto row=popup->SourceRectangle("BtnModel");
        popup->SetHeight(row[1]*2+row[3]*2);popup->SetPosition(x,y);popup->SetPresented(true);
    }
    ~Impl() {
        try {popup->BindInput({},{});popup->SetPresented(false);view->BindInput({});view->SetPresented(false);} catch (...) {}
    }

    void Populate(unsigned value, std::optional<std::uint32_t> keep={}) {
        if(value>=categories.size())throw std::out_of_range("Property category");
        const auto scroll=keep?view->Snapshot().scroll:0.f;
        category=value;
        PropertyWindowList::Populate(state,value,false,*this);
        if(keep){
            const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto& row){return row.sequence==*keep;});
            if(row!=rows.end())hover=static_cast<int>(row-rows.begin());
        }
        filling=true;
        try {
            view->SetRows(rows);
            view->SetHover(hover,true);
            view->SetScroll(scroll);
        } catch (...) {filling=false;throw;}
        filling=false;
        Details();
    }
    void MoveCategory(int step) {
        Populate(static_cast<unsigned>((static_cast<int>(category)+step+6)%6));
    }
    void Details() {
        const auto sequence=view->HoveredSequence();
        const auto record=sequence?host.inventory->FindSequence(*sequence):std::nullopt;
        if(!record){ClearDetails(state);return;}
        const auto& item=host.property_catalog.at(record->id);
        view->SetText("PropertyDescription",item.description);
        view->SetText("PropertyProp",item.property);
    }
    float ScrollPosition(unsigned) override {return view->Snapshot().scroll;}
    unsigned FirstSelectedItem(unsigned) override {return 0;}
    unsigned SelectedRow(unsigned,unsigned) override {throw std::logic_error("Property has no retained row selection");}
    void InitializeScratch() override {cells.clear();}
    void CleanupScratch() override {cells.clear();}
    void SetItemPanel(PropertyWindowState&,bool) override {} // System host owns the GPU preview at frame boundaries.
    void ResetList(unsigned) override {rows.clear();hover=-1;}
    std::vector<unsigned> RecentItemSequences() override {
        const auto values=host.inventory->Recent();
        return {values.begin(),values.end()};
    }
    void ReleaseRecentItems() override {}
    std::optional<PropertyInventoryRecord> Record(std::optional<portable::InventoryRecord> record) {
        if(!record)return {};
        return PropertyInventoryRecord{record->sequence,record->sequence,record->count,host.property_catalog.at(record->id).name};
    }
    std::optional<PropertyInventoryRecord> RecentItem(unsigned key) override {return Record(host.inventory->FindSequence(key));}
    std::optional<PropertyInventoryRecord> FeaturedItem(unsigned group) override {return Record(host.inventory->Featured(group));}
    unsigned CategoryItemCount(unsigned group) override {return static_cast<unsigned>(host.inventory->CategoryCount(group));}
    std::optional<PropertyInventoryRecord> CategoryItem(unsigned group,unsigned index) override {return Record(host.inventory->AtReverse(group,index));}
    std::string ConvertToUtf8(std::string_view text) override {return std::string(text);}
    std::string FormatCount(std::int32_t count) override {return std::to_string(count);}
    void AddRow(unsigned) override {rows.emplace_back();}
    unsigned CreateItem(unsigned,std::string_view text,unsigned bytes,unsigned table) override {
        if(bytes!=PropertyWindowList::kItemBytes || table!=PropertyWindowList::kItemVtable)
            throw std::invalid_argument("Property list item identity");
        cells.emplace_back(text);
        return static_cast<unsigned>(cells.size());
    }
    void WriteItemDataKey(unsigned,unsigned sequence) override {item_sequence=sequence;}
    void SetItem(unsigned,unsigned cell,unsigned col,unsigned row) override {
        if(col==0){rows.at(row).name=cells.at(cell-1);rows.at(row).sequence=item_sequence;}
        else if(col==1)rows.at(row).right_text=cells.at(cell-1);
        else throw std::out_of_range("Property list column");
    }
    void SetImage(unsigned window,std::string_view set,std::string_view) override {
        if(window!=category_image_id || set!="zi0")throw std::invalid_argument("Property category caption");
        view->SetVariant("PropertyText",category);
        view->SetVariant("PropertyClassImage",category);
    }
    unsigned RowCount(unsigned) override {return static_cast<unsigned>(rows.size());}
    void SetHoverRow(unsigned,unsigned row) override {hover=static_cast<int>(row);}
    void SetScrollPosition(unsigned,float) override {throw std::logic_error("Property refresh does not preserve scroll");}
    void SetSelected(unsigned button,bool selected) override {view->SetSelected(categories.at((button-64)/4),selected);}
    void ClearDetails(PropertyWindowState&) override {
        view->SetText("PropertyDescription","");
        view->SetText("PropertyProp","");
    }
};

RmlPropertyBrowser::RmlPropertyBrowser(portable::ChapterHost& host,std::shared_ptr<portable::PropertyView> view,
    std::shared_ptr<portable::PopupMenuView> popup,std::shared_ptr<portable::RoleSelectorView> selector,
    SceneRecoveryActions actions,ConfirmDiscard confirm)
    :impl_(std::make_unique<Impl>(host,std::move(view),std::move(popup),std::move(selector),std::move(actions),
         std::move(confirm))) {}
RmlPropertyBrowser::~RmlPropertyBrowser()=default;
void RmlPropertyBrowser::Open(){impl_->view->SetPresented(true);impl_->Populate(0);}
void RmlPropertyBrowser::Close(){
    ++impl_->generation;
    impl_->action_item.reset();
    impl_->targets.Close();
    impl_->popup->SetPresented(false);
    impl_->view->SetPresented(false);
}
std::optional<std::uint32_t> RmlPropertyBrowser::TakeSaveItemRequested() noexcept{return std::exchange(impl_->pending_save_item,{});}
bool RmlPropertyBrowser::ModalActive()const{return impl_->targets.Presented() || impl_->popup->Presented();}
void RmlPropertyBrowser::Update(float elapsed){impl_->view->Update(elapsed);impl_->targets.Update(elapsed);}
void RmlPropertyBrowser::PointerMove(float x,float y){
    if(impl_->targets.Presented())impl_->targets.PointerMove(x,y);
    else if(impl_->popup->Presented())impl_->popup->PointerMove(x,y);
    else impl_->view->PointerMove(x,y);
}
void RmlPropertyBrowser::PointerDown(){
    if(impl_->targets.Presented())impl_->targets.PointerDown();
    else if(impl_->popup->Presented())impl_->popup->PointerDown();
    else impl_->view->PointerDown();
}
void RmlPropertyBrowser::PointerUp(){
    if(impl_->targets.Presented())impl_->targets.PointerUp();
    else if(impl_->popup->Presented())impl_->popup->PointerUp();
    else impl_->view->PointerUp();
}
void RmlPropertyBrowser::PointerCancel(){
    if(impl_->targets.Presented())impl_->targets.PointerCancel();
    else if(impl_->popup->Presented())impl_->popup->PointerCancel();
    else impl_->view->PointerCancel();
}
void RmlPropertyBrowser::Refresh(){impl_->Populate(impl_->category);}
std::optional<EquipmentPreviewSelection> RmlPropertyBrowser::Preview() const {
    const auto sequence=impl_->view->HoveredSequence();
    const auto record=sequence?impl_->host.inventory->FindSequence(*sequence):std::nullopt;
    if(!record || !record->count)return std::nullopt;
    const auto& item=impl_->host.property_catalog.at(record->id);
    if(item.model.empty())return std::nullopt;
    return EquipmentPreviewSelection{record->sequence,record->category,item.model,item.texture,true};
}
bool RmlPropertyBrowser::TakeEarthBallRequested() noexcept{return std::exchange(impl_->earthball_requested,false);}
bool RmlPropertyBrowser::Key(unsigned key){
    if(impl_->targets.Presented()){impl_->targets.Key(key);return true;}
    if(impl_->popup->Presented()){impl_->popup->Key(key);return true;}
    if(key==28 && impl_->CanUseEarthBall()){impl_->earthball_requested=true;return true;}
    if(key==28){const auto r=impl_->view->Rectangle("PropertyList");impl_->ShowActions(r[0]+r[2]*.5f,r[1]+r[3]*.5f);return true;}
    if(key>=2 && key<=7){impl_->Populate(key-2);return true;}
    if(key==203 || key==205){impl_->MoveCategory(key==203?-1:1);return true;}
    if(key==200 || key==208){
        const auto list=impl_->view->Snapshot();
        if(!list.rows.empty()){
            const auto row=std::clamp(list.hover+(key==200?-1:1),0,static_cast<int>(list.rows.size()-1));
            impl_->view->SetHover(row,true);
            impl_->Details();
        }
        return true;
    }
    return false;
}
}
