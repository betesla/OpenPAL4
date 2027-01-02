#pragma once

#include "core/inventory/inventory.h"
#include "core/scene/application_states.h"
#include "core/scripting/script_global_variable_registry.h"
#include "core/session/game_session.h"
#include "ui/rmlui/rmlui_store_presentation.h"
#include <algorithm>
#include <SDL.h>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
class TestStoreInput {
public:
    TestStoreInput(std::string shop, std::string npc,bool trade_only=false)
        : shop_(std::move(shop)), npc_(std::move(npc)), trade_only_(trade_only) {}

    [[nodiscard]] bool InteractionStarted() const noexcept { return step_ != Step::approach; }
    [[nodiscard]] bool Complete() const noexcept { return step_ == Step::complete; }
    [[nodiscard]] const char* CaptureName(StorePage page) const noexcept {
        if (!trade_only_) return nullptr;
        if (page == StorePage::selector && step_ == Step::selector) return "trade-selector.bmp";
        if (page != StorePage::trade) return nullptr;
        switch (step_) {
        case Step::buy_row: return "trade-buy.bmp";
        case Step::ad_release: return "trade-keyboard.bmp";
        case Step::released: return "trade-quantity.bmp";
        case Step::buy_prompt: return "trade-confirm.bmp";
        case Step::sell_confirm: return "trade-sell.bmp";
        default: return nullptr;
        }
    }

    template<class Key, class Click, class Scroll>
    void Tick(portable::ChapterHost& host, const RmlStorePresentation& ui,
        const RmlQuestDialog& quest, Key key, Click click, Scroll scroll) {
        if (!host.application_states || !host.arena || !host.game || !host.inventory || !host.player_equipment)
            return;
        const auto state = host.application_states->CurrentStateId();
        const auto& trade = host.trade.View();
        const auto fieldReady = [&] {
            return state == 1u && portable::ChapterWorldReady(host) &&
                host.controller.Initialized() && host.controller.State().enabled &&
                !portable::ChapterTextWindowView(host).visible && !(host.dialog && host.dialog->Visible()) &&
                ((host.game->State() == portable::ScriptState::finished && host.game->Depth() == 1) ||
                 (host.game->State() == portable::ScriptState::idle && host.game->Depth() == 0));
        };
        const auto questVariable = [&] {
            const auto global = shop_ == "shop010" ? pal4::ScriptNamedVariable::Shop010 :
                shop_ == "shop031" ? pal4::ScriptNamedVariable::Shop031 :
                shop_ == "shop021" ? pal4::ScriptNamedVariable::Shop006 : pal4::ScriptNamedVariable::Shop026;
            return host.game_globals[11 + static_cast<std::size_t>(global)];
        };
        const unsigned quantity = items_ ? 2u : 1u;
        switch (step_) {
        case Step::approach: {
            if (!fieldReady() || !host.scene_npcs)
                return;
            const auto& leader = host.players.Slots()[host.players.Leader()];
            const auto index = host.scene_npcs->FindInteraction(leader.position);
            if (!index || host.scene_npcs->States()[*index].name != npc_)
                return;
            money_ = host.inventory->Money();
            stock_ = host.player_equipment->Instances().size();
            key(SDLK_SPACE);
            host.trace << "test store interacted npc=" << npc_ << " money=" << money_ << std::endl;
            step_ = Step::selector;
            break;
        }
        case Step::selector:
            if (ui.Page() != StorePage::selector)
                return;
            Require(state == 4u && trade.shop == shop_, "wrong shop or application state");
            Require(trade.categories[0] || trade.categories[1] || trade.categories[2], "shop has no supported category");
            RequirePackedSelector(ui);
            recipe_ = trade.categories[2] && (shop_=="shop021" || (!trade.categories[0] && !trade.categories[1]));
            items_ = !recipe_ && trade.categories[1];
            testQuest_ = trade.quest_visible && !trade_only_;
            if(!trade_only_ && (shop_=="shop010" || shop_=="shop031"))
                Require(questVariable() == 0 && trade.quest_visible, "quest prerequisite did not match this checkpoint");
            if(testQuest_)Require((shop_=="shop010" || shop_=="shop031" || shop_=="shop021" || shop_=="shop032") && questVariable()==0,
                "unsupported quest or unexpected initial quest state");
            click(ui.ControlCenter(recipe_ ? "BtnBuyDescription" : items_ ? "BtnBuyProp" : "BtnBuyEquip"));
            step_ = Step::buy_row;
            break;
        case Step::buy_row: {
            Require(trade.buying && trade.category == (recipe_ ? 2u : items_ ? 1u : 0u), "purchase list did not open");
            const auto row = std::find_if(trade.rows.begin(), trade.rows.end(), [&](const auto& item) {
                return item.price > 0 && item.price <= static_cast<unsigned>(money_) / quantity &&
                    (!items_ || item.max_quantity >= quantity) && (!recipe_ || !host.inventory->HasPrescription(item.subtype,item.id));
            });
            if(row==trade.rows.end()) {
                Require(trade.multiple_pages && (searchedPages_ & (1u<<trade.page))==0,
                    "checkpoint cannot afford a test purchase on any page");
                searchedPages_|=1u<<trade.page;
                click(ui.ControlCenter("BtnRightArrow"));
                break;
            }
            buyRow_ = static_cast<unsigned>(row - trade.rows.begin());
            product_ = row->id;
            price_ = row->price;
            recipeType_ = row->subtype;
            if (items_)
                stock_ = host.inventory->Count(product_);
            if(const auto point=ui.ListRowCenter(buyRow_))click(point);
            else {ScrollToRow(host,ui,buyRow_,trade.rows.size(),scroll);break;}
            lastListScroll_.reset();
            step_ = Step::buy_confirm;
            break;
        }
        case Step::buy_confirm:
            Require(trade.selected == buyRow_, "click did not select the catalogue row");
            Require(trade.prompt==0x2cu && host.inventory->Money()==money_, "single click did not request purchase confirmation");
            if(!items_){step_=Step::buy_prompt;break;}
            Require(trade.rows[buyRow_].quantity==1, "single click did not request one item");
            key(SDLK_ESCAPE);
            step_=Step::buy_cancelled;
            break;
        case Step::buy_cancelled:
            Require(!trade.prompt && !trade.rows[buyRow_].quantity && host.inventory->Money()==money_,
                    "cancelling a single purchase left a pending quantity or charge");
#if PAL4_SDL_DESKTOP_INPUT
            if(trade_only_){
                HoldKey(SDLK_d,true);
                step_=Step::ad_add;
                break;
            }
            step_=Step::buy_adjust;
            break;
        case Step::ad_add:
            if(trade.rows[buyRow_].quantity<quantity)break;
            HoldKey(SDLK_d,false);
            releasedAt_=SDL_GetTicks();
            step_=Step::ad_release;
            break;
        case Step::ad_release:
            if(SDL_GetTicks()-releasedAt_<220)break;
            Require(trade.rows[buyRow_].quantity==quantity && trade.total_price==quantity*price_, "D kept repeating on release");
            HoldKey(SDLK_a,true);
            step_=Step::ad_sub;
            break;
        case Step::ad_sub:
            if(trade.rows[buyRow_].quantity)break;
            HoldKey(SDLK_a,false);
            Require(!trade.total_price, "A did not clear the total");
            host.trace<<"test store keyboard D hold, release, A hold passed"<<std::endl;
#endif
            step_=Step::buy_adjust;
            break;
        case Step::buy_adjust:
            if(trade_only_){
                click(ui.ListRowCenter(buyRow_,true),true,false);
                step_=Step::holding;
                break;
            }
            if (items_ && trade.rows[buyRow_].quantity < quantity) {
                key(SDLK_RIGHT);
                break;
            }
            click(ui.ControlCenter("BtnOk"));
            step_ = Step::buy_prompt;
            break;
        case Step::holding:
            if(trade.rows[buyRow_].quantity<quantity)break;
            click(ui.ListRowCenter(buyRow_,true),false,true);
            step_=Step::released;
            break;
        case Step::released:
            Require(trade.rows[buyRow_].quantity==quantity && trade.total_price==quantity*price_,
                    "holding the quantity arrow changed the total on release");
            host.trace<<"test store quantity held and released: "<<quantity<<std::endl;
            click(ui.ControlCenter("BtnOk"));
            step_=Step::buy_prompt;
            break;
        case Step::buy_prompt:
            Require(trade.prompt == 0x2cu && host.inventory->Money() == money_, "purchase did not wait for confirmation");
            key(SDLK_RETURN);
            step_ = Step::bought;
            break;
        case Step::bought: {
            const auto& instances = host.player_equipment->Instances();
            const bool stockChanged = recipe_ ? host.inventory->HasPrescription(recipeType_,product_) : items_ ? host.inventory->Count(product_) == stock_ + quantity :
                instances.size() == stock_ + 1 && instances.back().definition == product_;
            Require(trade.prompt == 0x108u && host.inventory->Money() == money_ - static_cast<int>(price_ * quantity) &&
                stockChanged, "purchase did not update live stock and money");
            if(recipe_)purchased_=product_;
            else if (items_) {
                const auto records = host.inventory->Records();
                const auto record = std::find_if(records.begin(), records.end(), [&](const auto& item) {
                    return item.id == product_;
                });
                Require(record != records.end(), "purchased property has no stock record");
                purchased_ = record->sequence;
            } else {
                purchased_ = instances.back().sequence;
            }
            host.trace << "test store purchased item=" << product_ << " sequence=" << purchased_
                       << " price=" << price_ << " quantity=" << quantity
                       << " money=" << host.inventory->Money() << std::endl;
            key(SDLK_RETURN);
            step_ = Step::buy_back;
            break;
        }
        case Step::buy_back:
            Require(!trade.prompt, "purchase result did not close");
            key(SDLK_ESCAPE);
            step_ = recipe_ ? Step::exit : Step::sell_enter;
            if(recipe_)moneyAfterTrade_=host.inventory->Money();
            break;
        case Step::sell_enter:
            Require(state == 4u && ui.Page() == StorePage::selector && host.game->Depth() > 0,
                "back from the merchandise list retired the trade script");
            click(ui.ControlCenter(items_ ? "BtnSellProp" : "BtnSellEquip"));
            searchedPages_=0;
            step_ = Step::sell_row;
            break;
        case Step::sell_row: {
            Require(!trade.buying && trade.category == (items_ ? 1u : 0u), "sale list did not open");
            const auto row = std::find_if(trade.rows.begin(), trade.rows.end(), [&](const auto& item) {
                return item.id == product_ && item.sequence == purchased_;
            });
            if(row==trade.rows.end()) {
                Require(trade.multiple_pages && (searchedPages_ & (1u<<trade.page))==0,
                    "purchased instance is missing from every sale page");
                searchedPages_|=1u<<trade.page;
                click(ui.ControlCenter("BtnRightArrow"));
                break;
            }
            Require(row->price==price_/4,"original resale price is missing");
            saleRow_ = static_cast<unsigned>(row - trade.rows.begin());
            if (const auto point = ui.ListRowCenter(saleRow_)) {
                click(point);
            } else {
                ScrollToRow(host,ui,saleRow_,trade.rows.size(),scroll);
                break;
            }
            lastListScroll_.reset();
            step_ = Step::sell_confirm;
            break;
        }
        case Step::sell_confirm:
            Require(trade.selected == saleRow_, "click did not select the purchased instance");
            if (items_ && trade.rows[saleRow_].quantity < quantity) {
                key(SDLK_RIGHT);
                break;
            }
            click(ui.ControlCenter("BtnOk"));
            step_ = Step::sell_prompt;
            break;
        case Step::sell_prompt:
            Require(trade.prompt == 0x2cu, "sale did not present confirmation");
            key(SDLK_RETURN);
            step_ = Step::sold;
            break;
        case Step::sold: {
            const bool stockRestored = items_ ? host.inventory->Count(product_) == stock_ :
                host.player_equipment->Instances().size() == stock_ &&
                std::none_of(host.player_equipment->Instances().begin(), host.player_equipment->Instances().end(),
                    [&](const auto& item) { return item.sequence == purchased_; }) &&
                host.player_equipment->Seen(product_);
            Require(trade.prompt == 0x108u && host.inventory->Money() == money_ - static_cast<int>((price_ - price_ / 4) * quantity) &&
                stockRestored, "sale did not remove the purchased stock and credit money");
            host.trace << "test store sold item=" << product_ << " sequence=" << purchased_
                       << " price=" << price_ / 4 << " quantity=" << quantity
                       << " money=" << host.inventory->Money() << std::endl;
            moneyAfterTrade_ = host.inventory->Money();
            key(SDLK_RETURN);
            step_ = Step::sell_back;
            break;
        }
        case Step::sell_back:
            Require(!trade.prompt, "sale result did not close");
            key(SDLK_ESCAPE);
            step_ = Step::exit;
            break;
        case Step::exit:
            Require(state == 4u && ui.Page() == StorePage::selector, "sale list did not return to selector");
            click(ui.ControlCenter(testQuest_ ? "BtnTask" : "BtnExit"));
            step_ = testQuest_ ? Step::quest_prompt : Step::field;
            break;
        case Step::quest_prompt:
            if (!quest.Active())
                return;
            Require(state == 10u && !trade.visible && host.game->Depth() > 1 && questVariable() == 0,
                "original quest did not suspend inside the modal frame");
            key(acceptQuest_ ? SDLK_RETURN : SDLK_ESCAPE);
            step_ = acceptQuest_ ? Step::field : Step::quest_retry;
            break;
        case Step::quest_retry:
            if (!fieldReady())
                return;
            Require(questVariable() == 0 && host.inventory->Money() == moneyAfterTrade_,
                "declining the quest changed the original variable or money");
            host.trace << "test store quest declined shop=" << shop_ << " value=0" << std::endl;
            acceptQuest_ = true;
            key(SDLK_SPACE);
            step_ = Step::quest_reopen;
            break;
        case Step::quest_reopen:
            if (ui.Page() != StorePage::selector)
                return;
            Require(trade.shop == shop_ && trade.quest_visible, "declined quest did not remain available");
            click(ui.ControlCenter("BtnTask"));
            step_ = Step::quest_prompt;
            break;
        case Step::field:
            if (!fieldReady() || trade.visible || ui.Active())
                return;
            if (testQuest_) {
                Require(questVariable() == 1 && host.inventory->Money() == moneyAfterTrade_ &&
                    (recipe_ ? host.inventory->HasPrescription(recipeType_,product_) : items_ ? (shop_=="shop021" && product_==3167u ? host.inventory->Count(product_)==stock_+1 : host.inventory->Count(product_)==stock_) :
                     host.player_equipment->Instances().size()==stock_), "accepting the quest did not preserve the actual trade and script state");
                host.trace << "test store quest accepted shop=" << shop_ << " value=1" << std::endl;
                if (shop_ == "shop031")
                    Require(host.inventory->Count(3020)<5, "fixture must precede acquiring five dates for the quest");
                key(SDLK_SPACE);
                step_ = Step::accepted_reopen;
                break;
            }
            step_ = Step::finish;
            break;
        case Step::accepted_reopen:
            if (ui.Page() != StorePage::selector)
                return;
            Require(trade.shop == shop_ && !trade.quest_visible && questVariable() == 1,
                "shop still offers the accepted quest");
            host.trace << "test store reopened after quest shop=" << shop_ << std::endl;
            click(ui.ControlCenter("BtnExit"));
            step_ = Step::finish;
            break;
        case Step::finish:
            if (!fieldReady() || trade.visible || ui.Active())
                return;
            host.trace << "test store completed shop=" << shop_ << " story=" << host.game_globals[0] << std::endl;
            step_ = Step::complete;
            break;
        case Step::complete:
            break;
        }
    }
private:
    static void RequirePackedSelector(const RmlStorePresentation& ui) {
        const auto exit = ui.ControlCenter("BtnExit");
        const auto footer = ui.ControlCenter("imgBottom");
        Require(exit && footer, "shop selector missing exit or footer");
        float previous = -1.f;
        for (auto name : {"BtnBuyEquip", "BtnSellEquip", "BtnBuyProp", "BtnSellProp",
                          "BtnBuyDescription", "BtnTask", "BtnSmith"}) {
            if (const auto button = ui.ControlCenter(name))
                previous = std::max(previous, (*button)[1]);
        }
        // Physical centres: the footer belongs immediately under Exit,
        // less than one button pitch away, regardless of viewport scale.
        const auto gap = (*footer)[1] - (*exit)[1];
        Require(previous >= 0 && gap > 0 && gap < (*exit)[1] - previous,
                "shop selector has a gap after exit");
    }
    template<class Scroll>
    void ScrollToRow(portable::ChapterHost& host,const RmlStorePresentation& ui,
                     unsigned row,std::size_t count,Scroll& scroll){
        const auto range=ui.ListScrollRange();
        Require(range.has_value(),"trade list scroll is unavailable");
        const auto [offset,maximum]=*range;
        host.trace<<"test store scroll target="<<row<<" rows="<<count
                  <<" offset="<<offset<<" maximum="<<maximum<<std::endl;
        Require(!lastListScroll_ || offset>*lastListScroll_,
                "trade list scroll input did not advance toward the row");
        Require(offset<maximum,"trade list reached its end without exposing the target row");
        lastListScroll_=offset;
        scroll(ui.ControlCenter("List"));
    }

    static void Require(bool value, const char* message) {
        if (!value)
            throw std::runtime_error(message);
    }
    static void HoldKey(SDL_Keycode key,bool down){
        SDL_Event event{};
        event.type=down?SDL_KEYDOWN:SDL_KEYUP;
        event.key.keysym.sym=key;
        event.key.state=down?SDL_PRESSED:SDL_RELEASED;
        SDL_PushEvent(&event);
    }
    Uint32 releasedAt_{};
    enum class Step { approach, selector, buy_row, buy_confirm, buy_cancelled, ad_add, ad_release, ad_sub, buy_adjust,
                      holding, released, buy_prompt, bought, buy_back,
                      sell_enter, sell_row, sell_confirm, sell_prompt, sold, sell_back, exit,
                      quest_prompt, quest_retry, quest_reopen, field, accepted_reopen, finish, complete };
    Step step_{Step::approach};
    std::string shop_, npc_;
    bool trade_only_{}, items_{}, recipe_{}, testQuest_{}, acceptQuest_{};
    int money_{}, moneyAfterTrade_{};
    std::size_t stock_{};
    std::optional<float> lastListScroll_;
    unsigned product_{}, price_{}, purchased_{}, buyRow_{}, saleRow_{}, recipeType_{}, searchedPages_{};
};
}
