#include "rmlui_property_targets.h"

#include "core/characters/player.h"
#include "core/session/game_session.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace pal4::sdl_game {
namespace {
std::string Control(std::string_view prefix, unsigned card) {
    return std::string(prefix) + std::to_string(card);
}

std::array<float, 2> RelativePosition(portable::RoleSelectorView& view,
                                      std::string_view control) {
    const auto rectangle = view.LocalRectangle(control);
    const auto parent = view.ParentExtent(control);
    if (parent[0] <= 0 || parent[1] <= 0)
        throw std::runtime_error("Role selector source parent has no extent");
    return {rectangle[0] / parent[0], rectangle[1] / parent[1]};
}

void SetRelativePosition(portable::RoleSelectorView& view, std::string_view control,
                         const std::array<float, 2>& position) {
    const auto parent = view.ParentExtent(control);
    view.SetPosition(control, position[0] * parent[0], position[1] * parent[1]);
}

float BarWidth(std::int32_t value, std::int32_t maximum, float full_width) {
    if (maximum <= 0 || value <= 0) return 0.f;
    return full_width * static_cast<float>(value) / static_cast<float>(maximum);
}
} // namespace

RmlPropertyTargets::RmlPropertyTargets(
    portable::ChapterHost& host, std::shared_ptr<portable::RoleSelectorView> view)
    : host_(host), view_(std::move(view)),
      assets_([&host](std::string_view member) { return portable::ReadUiMember(host, member); }) {
    if (!view_) throw std::invalid_argument("Property targets require a RoleSelector view");

    constexpr std::array<std::string_view, 3> bars{"ImgHp", "ImgMp", "ImgRage"};
    for (unsigned card = 0; card < 4; ++card) {
        panel_positions_[card] = RelativePosition(*view_, Control("PanelRole", card));
        button_positions_[card] = RelativePosition(*view_, Control("BtnRole", card));
        for (unsigned bar = 0; bar < bars.size(); ++bar)
            full_widths_[card][bar] = view_->LocalRectangle(Control(bars[bar], card))[2];
    }
    view_->BindInput(
        [this](const auto& event) { OnPointer(event); },
        [this](std::uint32_t scan) { OnKey(scan); });
    view_->SetPresented(false);
}

RmlPropertyTargets::~RmlPropertyTargets() {
    try {
        view_->BindInput({}, {});
        view_->BindPointerRelease({});
        view_->SetPresented(false);
    } catch (...) {}
}

void RmlPropertyTargets::Open(Selection selection) {
    if (!selection) throw std::invalid_argument("Property target callback is required");
    if (!host_.players.Prepared()) throw std::logic_error("Property targets require a player roster");
    Close();
    selection_ = std::move(selection);
    selected_ = 0;
    try {
        Refresh();
        view_->SetPresented(true);
        Highlight();
    } catch (...) {
        selection_ = {};
        view_->SetPresented(false);
        throw;
    }
}

void RmlPropertyTargets::Close() {
    view_->PointerCancel();
    view_->SetPresented(false);
    selection_ = {};
    players_.clear();
    selected_ = 0;
}

bool RmlPropertyTargets::Presented() const noexcept {
    return view_->Presented();
}

void RmlPropertyTargets::Refresh() {
    if (!host_.players.Prepared()) throw std::logic_error("Property targets require a player roster");
    const auto& slots = host_.players.Slots();
    players_.clear();
    for (unsigned slot = 0; slot < slots.size(); ++slot)
        if (slots[slot].inventory_enabled) players_.push_back(slot);
    std::stable_sort(players_.begin(), players_.end(), [&](unsigned left, unsigned right) {
        return std::bit_cast<std::int32_t>(slots[left].script_index) <
               std::bit_cast<std::int32_t>(slots[right].script_index);
    });
    if (selected_ >= players_.size()) selected_ = 0;

    constexpr std::array<const char*, 4> portraits{"tianhe2", "lingsha2", "mengli2", "ziying2"};
    constexpr std::array<std::string_view, 3> bars{"ImgHp", "ImgMp", "ImgRage"};
    for (unsigned card = 0; card < 4; ++card) {
        const auto panel = Control("PanelRole", card);
        const auto button = Control("BtnRole", card);
        const bool visible = card < players_.size();
        view_->SetVisible(panel, visible);
        view_->SetVisible(button, visible);
        if (!visible) continue;

        const unsigned player = players_[card];
        const auto& progress = slots[player].progress;
        const auto hp_max = std::bit_cast<std::int32_t>(progress.effective.core[0]);
        const auto mp_max = std::bit_cast<std::int32_t>(progress.effective.core[2]);
        view_->SetText(Control("StaticHp", card),
                       std::to_string(progress.hp) + "/" + std::to_string(hp_max));
        view_->SetText(Control("StaticMp", card),
                       std::to_string(progress.mp) + "/" + std::to_string(mp_max));
        view_->SetText(Control("StaticRage", card), std::to_string(progress.rage) + "/100");
        view_->SetWidth(Control(bars[0], card), BarWidth(progress.hp, hp_max, full_widths_[card][0]));
        view_->SetWidth(Control(bars[1], card), BarWidth(progress.mp, mp_max, full_widths_[card][1]));
        view_->SetWidth(Control(bars[2], card), BarWidth(progress.rage, 100, full_widths_[card][2]));
        view_->SetImage(Control("ImgRole", card), assets_.Image("imagesets/kuang_0.imageset", portraits[player]));

        const unsigned position = (players_.size() <= 2 ? 1u : 0u) + card;
        SetRelativePosition(*view_, panel, panel_positions_[position]);
        SetRelativePosition(*view_, button, button_positions_[position]);
    }

    if (!players_.empty()) {
        const auto first = view_->LocalRectangle("PanelRole0");
        const auto last = view_->LocalRectangle(Control("PanelRole", unsigned(players_.size() - 1)));
        const auto first_parent = view_->ParentExtent("PanelRole0");
        const auto last_parent = view_->ParentExtent(Control("PanelRole", unsigned(players_.size() - 1)));
        const auto close = view_->LocalRectangle("PanelClose");
        const auto close_parent = view_->ParentExtent("PanelClose");
        const float center = ((last[0] + last[2]) / last_parent[0] + first[0] / first_parent[0]) * .5f;
        view_->SetPosition("PanelClose", center * close_parent[0] - close[2] * .5f, close[1]);
    }
    Highlight();
}

bool RmlPropertyTargets::Key(unsigned scan) {
    if (!Presented()) return false;
    view_->Key(scan);
    return true;
}

void RmlPropertyTargets::OnKey(unsigned scan) {
    if (!Presented()) return;
    if (scan == 1) {
        Close();
        return;
    }
    if (players_.empty()) return;
    if (scan == 203) selected_ = (selected_ + unsigned(players_.size()) - 1) % unsigned(players_.size());
    else if (scan == 205) selected_ = (selected_ + 1) % unsigned(players_.size());
    else if (scan == 28) {
        view_->Activate(Control("BtnRole", selected_));
        return;
    } else return;
    Highlight();
}

void RmlPropertyTargets::OnPointer(const portable::RoleSelectorPointerEvent& event) {
    if (!Presented()) return;
    if (event.control == "BtnClose") {
        if (event.kind == portable::RoleSelectorPointerEvent::Kind::activate) Close();
        return;
    }
    for (unsigned card = 0; card < players_.size(); ++card) {
        if (event.control != Control("BtnRole", card)) continue;
        selected_ = card;
        Highlight();
        if (event.kind == portable::RoleSelectorPointerEvent::Kind::activate) Choose(card);
        return;
    }
}

void RmlPropertyTargets::Choose(unsigned card) {
    if (card >= players_.size() || !selection_) return;
    const auto callback = selection_;
    const auto player = players_[card];
    callback(player);
}

void RmlPropertyTargets::Highlight() {
    for (unsigned card = 0; card < 4; ++card)
        view_->SetSelected(Control("BtnRole", card), card < players_.size() && card == selected_);
}

void RmlPropertyTargets::PointerMove(float x, float y) { view_->PointerMove(x, y); }
void RmlPropertyTargets::PointerDown() { view_->PointerDown(); }
void RmlPropertyTargets::PointerUp() { view_->PointerUp(); }
void RmlPropertyTargets::PointerCancel() { view_->PointerCancel(); }
void RmlPropertyTargets::Update(float elapsed) { view_->Update(elapsed); }

} // namespace pal4::sdl_game
