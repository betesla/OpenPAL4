#include "rmlui_combat_sequence.h"

#include "core/characters/actor_manager_player_status_texts.h"
#include "core/combat/combat_console.h"
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/combat/combat_monster_model.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_start_owner.h"
#include "ui/game/control_page_view.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
namespace {
constexpr std::array<std::string_view,9> kIcons{"StaticRole1","StaticRole2","StaticRole3",
    "StaticMonster1","StaticMonster2","StaticMonster3","StaticMonster4","StaticMonster5","StaticMonster6"};
constexpr std::uint32_t kConsole=0x1000u,kIcon=0x2000u,kCount=0x4000u;

NativeCombatSequence CollectSequence(portable::CombatStartOwner& start) {
    const auto* stage=start.StageEntry();
    if(!stage)throw std::logic_error("Combat sequence requires a live stage");
    auto& registry=start.Registry();
    auto& manager=start.ManagerEvents();
    auto& roster=start.Roster();
    NativeCombatSequence result;
    for(const auto actor:stage->PlayerStage()) {
        auto& model=registry.Player(actor);
        const auto& players=roster.Players();
        const auto entry=std::find_if(players.begin(),players.end(),[&](const auto& player){return player.actor==actor;});
        if(entry==players.end() || entry->model.get()!=&model)
            throw std::logic_error("Combat sequence Player roster mismatch");
        NativeCombatSequenceActor item;
        item.address=actor;item.slot=entry->position;item.state_three=model.ActorState().current[77]==3u;
        if(!item.state_three) {
            item.image=ActorManagerPlayerStatusTexts::TextForRole(model.RoleData().words[4]);
            item.progress=manager.Progress(actor);
        }
        result.players.push_back(std::move(item));
    }
    for(const auto actor:stage->Stage()) {
        auto& model=registry.Monster(actor);
        NativeCombatSequenceActor item;
        item.address=actor;item.slot=model.Slot();item.state_three=model.HealthState()==3;
        if(!item.state_three) {
            const auto* value=model.BaseProperties().Find("MA_ICON");
            const auto* icon=value?std::get_if<std::string>(value):nullptr;
            if(!icon || icon->empty())throw std::logic_error("Combat Monster MA_ICON is unavailable");
            item.image=*icon;item.progress=manager.Progress(actor);
        }
        result.monsters.push_back(std::move(item));
    }
    for(std::size_t i=0;i<roster.Monsters().size();++i) {
        const auto actor=roster.MonsterActor(i);
        const auto action=manager.ActionState(actor);
        NativeCombatSequenceActor item;
        item.address=actor;item.state_zero=action==0u;
        item.ready=(action==1u || action==2u || action==5u) && registry.Monster(actor).HealthState()!=3;
        result.all_monsters.push_back(std::move(item));
    }
    return result;
}

class Cursor final : public ICombatConsoleActorIterator {
public:
    explicit Cursor(const std::vector<NativeCombatSequenceActor>& actors):actors_(actors){}
    bool AtEnd() override {return index_==actors_.size();}
    std::uint32_t Current() override {return actors_.at(index_).address;}
    void Advance() override {if(!AtEnd())++index_;}
private:
    const std::vector<NativeCombatSequenceActor>& actors_;
    std::size_t index_{};
};

class SequenceRuntime final : public ICombatConsoleSceneRuntime {
public:
    SequenceRuntime(portable::ControlPageView& view,portable::DialogAssets& assets,
        std::map<std::string,portable::UiImage,std::less<>>& images,
        const NativeCombatSequence& actors,std::uint32_t mode)
        :view_(view),assets_(assets),images_(images),actors_(actors),mode_(mode) {
        constexpr std::string_view rail="StaticActionSequence";
        const auto width=view_.Rectangle(rail)[2];
        // CombatMainWindow.rml puts the rail and its icons in the same
        // centered source layer. SetPosition uses coordinates in that layer.
        const auto position=view_.RelativePosition(rail);
        const auto parent_size=view_.ParentSize(rail);
        const float x=position[0]*parent_size[0],y=position[1]*parent_size[1];
        bounds_={x-10.f,y-15.f,x+width-55.f};
    }
    std::uint32_t GameState() override {return mode_;}
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==kConsole+220u)return kCount;
        if(address>=kConsole+224u && address<kConsole+260u && address%4u==0u)
            return kIcon+(address-(kConsole+224u))/4u;
        throw std::out_of_range("Combat sequence slot");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(value>1u)throw std::out_of_range("Combat sequence icon flag");
        (void)kIcons.at(address-kIcon-280u);
        // Refresh reads visibility from the view. No legacy icon word is needed.
    }
    void SetChildVisible(std::uint32_t icon,bool visible) override {view_.SetVisible(kIcons.at(icon-kIcon),visible);}
    std::string ImageSetName() override {return "zhangdouxiaotouxiang0";}
    void SetImage(std::uint32_t icon,std::u32string_view set,std::u32string_view name) override {
        if(set!=U"zhangdouxiaotouxiang0" || name.empty())
            throw std::invalid_argument("Combat sequence original imageset");
        std::string key;
        for(const auto value:name) {
            if(!value || value>127)throw std::invalid_argument("Combat sequence icon name");
            key.push_back(static_cast<char>(value));
        }
        auto it=images_.find(key);
        if(it==images_.end())it=images_.emplace(key,assets_.Image("imagesets/zhangdouxiaotouxiang_0.imageset",key)).first;
        view_.SetImage(kIcons.at(icon-kIcon),it->second);
    }
    std::uint32_t SetPosition(std::uint32_t icon,std::uint32_t mode,std::uint32_t bounds) override {
        if(bounds!=kConsole+44u)throw std::invalid_argument("Combat sequence initial bounds");
        return SetPosition(icon,mode,bounds_[0],bounds_[1]);
    }
    std::uint32_t SetPosition(std::uint32_t icon,std::uint32_t mode,float x,float y) override {
        if(mode!=1u)throw std::invalid_argument("Combat sequence position mode");
        view_.SetPosition(kIcons.at(icon-kIcon),{x,y});
        return icon;
    }
    float ReadFloat(std::uint32_t address) override {
        if(address<kConsole+44u || address>kConsole+52u || address%4u!=0)
            throw std::out_of_range("Combat sequence coordinate");
        return bounds_.at((address-kConsole-44u)/4u);
    }
    std::uint32_t ActorFromEvent(std::uint32_t actor) override {(void)StageActor(actor);return actor;}
    std::int32_t ActorIndex(std::uint32_t actor) override {return static_cast<std::int32_t>(StageActor(actor).slot);}
    float ActorPositionProgress(std::uint32_t actor) override {return StageActor(actor).progress;}
    bool ActorState(std::uint32_t actor) override {return StageActor(actor).state_three;}
    std::string ActorImageName(std::uint32_t actor) override {return StageActor(actor).image;}
    std::unique_ptr<ICombatConsoleActorIterator> RoleActors() override {return std::make_unique<Cursor>(actors_.players);}
    std::unique_ptr<ICombatConsoleActorIterator> MonsterActors() override {return std::make_unique<Cursor>(actors_.monsters);}
    std::unique_ptr<ICombatConsoleActorIterator> CountMonsterActors() override {return std::make_unique<Cursor>(actors_.all_monsters);}
    bool ActorStateZero(std::uint32_t actor) override {return Find(actors_.all_monsters,actor).state_zero;}
    bool ActorReady(std::uint32_t actor) override {return Find(actors_.all_monsters,actor).ready;}
    void SetCombatCountText(std::uint32_t token,std::string_view text) override {
        if(token!=kCount)throw std::out_of_range("Combat sequence count control");
        view_.SetText("guaishuliang",text);
    }
private:
    static const NativeCombatSequenceActor& Find(const std::vector<NativeCombatSequenceActor>& actors,std::uint32_t actor) {
        const auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& item){return item.address==actor;});
        if(it==actors.end())throw std::invalid_argument("foreign Combat sequence actor");
        return *it;
    }
    const NativeCombatSequenceActor& StageActor(std::uint32_t actor) const {
        for(const auto& item:actors_.players)if(item.address==actor)return item;
        return Find(actors_.monsters,actor);
    }
    portable::ControlPageView& view_;
    portable::DialogAssets& assets_;
    std::map<std::string,portable::UiImage,std::less<>>& images_;
    const NativeCombatSequence& actors_;
    std::uint32_t mode_;
    std::array<float,3> bounds_{};
};
}

RmlCombatSequence::RmlCombatSequence(portable::ControlPageView& view,portable::UiReader reader)
    :view_(view),assets_(std::move(reader)) {}
void RmlCombatSequence::Refresh(portable::CombatStartOwner& start,const DialogManagerState& settings) {
    Refresh(CollectSequence(start),settings.Word(4u));
}
void RmlCombatSequence::Refresh(const NativeCombatSequence& actors,std::uint32_t display_mode) {
    const auto validate=[](const auto& list,std::uint32_t slots){
        std::set<std::uint32_t> used;
        for(const auto& item:list)
            if(!item.address || item.slot>=slots || !std::isfinite(item.progress) || !used.insert(item.slot).second)
                throw std::invalid_argument("invalid Combat stage sequence actor");
    };
    validate(actors.players,3u);validate(actors.monsters,6u);
    std::set<std::uint32_t> used;
    for(const auto& item:actors.all_monsters)
        if(!item.address || !used.insert(item.address).second)
            throw std::invalid_argument("invalid Combat sequence count roster");
    SequenceRuntime runtime(view_,assets_,images_,actors,display_mode);
    CombatConsoleWindow::Refresh(kConsole,runtime);
}
}
