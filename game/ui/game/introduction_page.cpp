#include "ui/game/introduction_page.h"
#include "ui/game/introduction_window_panel_events.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace {

constexpr std::array<const char*, 4> kMainButtons{
    "BtnHistory", "BtnStory", "BtnWorldview", "BtnSword"};
constexpr std::array<const char*, 5> kSubButtons{
    "BtnSub1", "BtnSub2", "BtnSub3", "BtnSub4", "BtnSub5"};
constexpr std::array<std::array<std::uint32_t, 5>, 4> kGroupRecordIds{{
    {{1u, 2u, 0u, 0u, 0u}},
    {{8u, 9u, 10u, 11u, 0u}},
    {{3u, 4u, 5u, 6u, 7u}},
    {{12u, 13u, 14u, 15u, 16u}}}};

}

IntroductionPage::IntroductionPage(std::unique_ptr<pal4::portable::IntroductionView> view):view_(std::move(view)){
    if(!view_)throw std::invalid_argument("missing introduction view");
}

IntroductionPage::~IntroductionPage() {
    Close();
}

void IntroductionPage::Open() {
    if(open_)throw std::logic_error("Introduction page already open");
    action_.reset();
    view_->Open([this](std::string_view name){
        if(name=="BtnClose"){RequestClose();return;}
        for(std::size_t i=0;i<kMainButtons.size();++i)if(name==kMainButtons[i]){SelectGroup(i);return;}
        for(std::size_t i=0;i<kSubButtons.size();++i)if(name==kSubButtons[i]){SelectRecord(i);return;}
    });
    open_=true;
    RefreshGroup();
}

void IntroductionPage::Close() {
    if (!open_) return;
    view_->Close();
    open_ = false;
    panel_visible_ = false;
    selected_group_.reset();
    selected_record_.reset();
    focus_index_ = 0u;
    focus_sub_ = false;
    visible_records_.fill(std::nullopt);
}

void IntroductionPage::AbandonGraphics() noexcept {
    view_->AbandonGraphics();
}

void IntroductionPage::Draw(float elapsed) {
    if (!std::isfinite(elapsed) || elapsed < 0.0f)
        throw std::invalid_argument("invalid introduction page delta");
    view_->Draw(elapsed);
}

void IntroductionPage::SetInformationText(std::string_view utf8) {
    view_->SetText(utf8);
}

void IntroductionPage::SetIntroductionRecords(
    std::span<const IntroductionRecord> records) {
    std::unordered_map<std::uint32_t, std::size_t> by_id;
    std::vector<IntroductionRecord> copied;
    copied.reserve(records.size());
    for (const auto& record : records) {
        if (record.id == 0u || record.name.empty() || record.body.empty())
            throw std::invalid_argument("invalid Introduction GameDB record");
        if (by_id.contains(record.id))
            throw std::invalid_argument("duplicate Introduction GameDB ID");
        const auto index = copied.size();
        copied.push_back(record);
        by_id.emplace(record.id, index);
    }

    std::array<std::vector<std::size_t>, 4> groups;
    for (std::size_t group = 0; group < kGroupRecordIds.size(); ++group) {
        for (const auto id : kGroupRecordIds[group]) {
            if (id == 0u) continue;
            const auto found = by_id.find(id);
            if (found != by_id.end()) groups[group].push_back(found->second);
        }
    }
    records_ = std::move(copied);
    groups_ = std::move(groups);
    selected_group_.reset();
    selected_record_.reset();
    visible_records_.fill(std::nullopt);
    if (open_) RefreshGroup();
}

void IntroductionPage::SelectGroup(const std::size_t group) {
    if (group >= groups_.size()) return;
    panel_visible_=true;
    view_->SetVisible("PanelInfo",true);
    selected_group_ = group;
    focus_sub_ = true;
    focus_index_ = 0u;
    for (std::size_t i = 0; i < kMainButtons.size(); ++i)
        view_->SetEnabled(kMainButtons[i],i != group);
    RefreshGroup();
}

void IntroductionPage::SelectRecord(const std::size_t slot) {
    if (!selected_group_ || slot >= visible_records_.size() ||
        !visible_records_[slot]) return;
    for (std::size_t i = 0; i < kSubButtons.size(); ++i)
        view_->SetEnabled(kSubButtons[i],i != slot);
    focus_sub_ = true;
    focus_index_ = slot;
    selected_record_ = visible_records_[slot];
    SetInformationText(records_[*visible_records_[slot]].body);
    RefreshNavigationHighlight();
}

void IntroductionPage::RefreshGroup() {
    if (!open_) return;
    if (!selected_group_) selected_group_ = 0u;
    const auto group = *selected_group_;
    for (std::size_t i = 0; i < kMainButtons.size(); ++i)
        view_->SetEnabled(kMainButtons[i],i != group);
    visible_records_.fill(std::nullopt);
    for (std::size_t slot = 0; slot < kSubButtons.size(); ++slot) {
        const auto button = kSubButtons[slot];
        if (slot < groups_[group].size()) {
            const auto index = groups_[group][slot];
            visible_records_[slot] = index;
            view_->SetButtonText(button,records_[index].name);
            view_->SetVisible(button,true);
            view_->SetEnabled(button,true);
        } else {
            view_->SetButtonText(button,{});
            view_->SetVisible(button,false);
            view_->SetEnabled(button,false);
        }
    }
    if (!groups_[group].empty()) {
        selected_record_ = groups_[group][0];
        panel_visible_=true;
        view_->SetVisible("PanelInfo",true);
        view_->SetEnabled(kSubButtons[0],false);
        SetInformationText(records_[groups_[group][0]].body);
    } else {
        selected_record_.reset();
        SetInformationText({});
    }
    RefreshNavigationHighlight();
}

void IntroductionPage::RefreshNavigationHighlight() {
    if (!open_) return;
    for (std::size_t i = 0; i < kMainButtons.size(); ++i)
        view_->SetSelected(kMainButtons[i],!focus_sub_ && focus_index_ == i);
    for (std::size_t i = 0; i < kSubButtons.size(); ++i)
        view_->SetSelected(kSubButtons[i],focus_sub_ && focus_index_ == i && visible_records_[i].has_value());
}

void IntroductionPage::PointerMove(float x, float y) { view_->PointerMove(x,y); }
void IntroductionPage::PointerDown() { view_->PointerDown(); }
void IntroductionPage::PointerUp() { view_->PointerUp(); }
void IntroductionPage::PointerCancel(){view_->PointerCancel();}
void IntroductionPage::Scroll(float pixels){view_->Scroll(pixels);}
pal4::portable::TextWindowSnapshot IntroductionPage::TextSnapshot() const{return view_->TextSnapshot();}
void IntroductionPage::MoveSelection(const int horizontal, const int vertical) {
    if (!open_) throw std::logic_error("Introduction page is not open");
    if ((horizontal == 0) == (vertical == 0))
        throw std::invalid_argument("Introduction navigation needs one direction");
    if (vertical != 0) {
        if (vertical > 0 && !focus_sub_ && selected_group_ &&
            !groups_[*selected_group_].empty()) {
            focus_sub_ = true;
            focus_index_ = std::min(focus_index_, groups_[*selected_group_].size() - 1u);
        } else if (vertical < 0 && focus_sub_) {
            focus_sub_ = false;
            focus_index_ = selected_group_.value_or(0u);
        }
    } else if (focus_sub_) {
        const auto count = selected_group_ ? groups_[*selected_group_].size() : 0u;
        if (count != 0u) {
            const auto next = static_cast<std::ptrdiff_t>(focus_index_) +
                              (horizontal < 0 ? -1 : 1);
            focus_index_ = static_cast<std::size_t>(
                std::clamp<std::ptrdiff_t>(next, 0, static_cast<std::ptrdiff_t>(count - 1u)));
        }
    } else {
        const auto next = static_cast<std::ptrdiff_t>(focus_index_) +
                          (horizontal < 0 ? -1 : 1);
        focus_index_ = static_cast<std::size_t>(
            std::clamp<std::ptrdiff_t>(next, 0,
                static_cast<std::ptrdiff_t>(kMainButtons.size() - 1u)));
    }
    RefreshNavigationHighlight();
}

void IntroductionPage::ActivateSelection() {
    if (!open_) throw std::logic_error("Introduction page is not open");
    if (focus_sub_) SelectRecord(focus_index_);
    else SelectGroup(focus_index_);
}

void IntroductionPage::HidePanel(){
    panel_visible_=false;view_->SetVisible("PanelInfo",false);
    for(auto name:kMainButtons)view_->SetEnabled(name,true);
    focus_sub_=false;focus_index_=selected_group_.value_or(0);RefreshNavigationHighlight();
}

bool IntroductionPage::HandleOriginalKey(std::uint32_t code){
    if(!open_)return false;
    if(panel_visible_){
        struct Input final:pal4::IIntroductionPanelInput {
            IntroductionPage& page;
            explicit Input(IntroductionPage& p):page(p){}
            void HidePanel() override{page.HidePanel();}
            bool SubVisible(std::uint32_t i) override{return page.visible_records_.at(i).has_value();}
            bool SubDisabled(std::uint32_t i) override{return page.visible_records_.at(i)&&page.selected_record_==page.visible_records_[i];}
            void ActivateSub(std::uint32_t i) override{page.SelectRecord(i);}
            float ScrollPosition() override{return page.view_->TextSnapshot().scroll;}
            void SetScrollPosition(float p) override{page.view_->Scroll(p-page.view_->TextSnapshot().scroll);}
        } input(*this);
        // The panel owns input while shown; an unhandled confirm must not
        // activate the obscured root navigation list.
        return pal4::IntroductionWindowPanelEvents::HandleInput(code,input);
    }
    if(code==1u){RequestClose();return true;}
    if(code==203u||code==205u){
        // All four original root buttons are visible/enabled after panel close.
        focus_sub_=false;focus_index_=(focus_index_+(code==203u?3u:1u))%kMainButtons.size();RefreshNavigationHighlight();return true;
    }
    if(code==28u){SelectGroup(focus_index_);return true;}
    return false;
}

void IntroductionPage::RequestClose() noexcept {
    if (!action_) action_ = IntroductionPageAction::close;
}

std::optional<std::uint32_t> IntroductionPage::SelectedRecordId() const noexcept {
    if (!selected_record_ || *selected_record_ >= records_.size()) return std::nullopt;
    return records_[*selected_record_].id;
}

std::optional<IntroductionPageAction> IntroductionPage::TakeAction() noexcept {
    auto action = action_;
    action_.reset();
    return action;
}
