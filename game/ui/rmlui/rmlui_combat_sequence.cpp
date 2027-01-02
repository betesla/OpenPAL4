#include "ui/game/ui_i18n.h"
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
constexpr std::array<std::string_view,12> kIcons{"StaticRole1","StaticRole2","StaticRole3",
    "StaticMonster1","StaticMonster2","StaticMonster3","StaticMonster4","StaticMonster5","StaticMonster6","ExtraRoleIcon","ExtraRoleIcon2","ExtraRoleIcon3"};
constexpr std::array<std::string_view,3> extraHp{"ExtraRoleHP","ExtraRoleHP2","ExtraRoleHP3"};
constexpr std::array<std::string_view,6> kEnemyHp{"EnemyHP1","EnemyHP2","EnemyHP3","EnemyHP4","EnemyHP5","EnemyHP6"};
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
    explicit Cursor(const std::vector<NativeCombatSequenceActor>& actors,bool role=false):actors_(actors),role_(role){SkipExtra();}
    bool AtEnd() override {return index_==actors_.size();}
    std::uint32_t Current() override {return actors_.at(index_).address;}
    void Advance() override {if(!AtEnd())++index_;SkipExtra();}
private:
    // The original role slot 3 aliases monster 0. Render it separately.
    void SkipExtra(){while(role_ && !AtEnd() && actors_[index_].slot>=3u)++index_;}
    const std::vector<NativeCombatSequenceActor>& actors_;
    std::size_t index_{};
    bool role_{};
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
    std::unique_ptr<ICombatConsoleActorIterator> RoleActors() override {return std::make_unique<Cursor>(actors_.players,true);}
    void DrawExtra(const NativeCombatSequenceActor& actor) {
        if(mode_==1u || actor.state_three)return;
        const auto icon=kIcon+6u+actor.slot;
        SetImage(icon,U"zhangdouxiaotouxiang0",std::u32string(actor.image.begin(),actor.image.end()));
        SetPosition(icon,1u,(bounds_[2]-bounds_[0])*actor.progress/64.f+bounds_[0],bounds_[1]);
        SetChildVisible(icon,true);
    }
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
    :view_(view),assets_(std::move(reader)),extended_(view.Snapshot().controls.contains("ExtraRoleIcon")) {}
void RmlCombatSequence::EnsureExtendedHud() {
    if(extended_)return;
    for(std::size_t i=9;i<kIcons.size();++i){
        view_.CopyControl("StaticRole1",kIcons[i],"Root");
        view_.SetInputBlocker(kIcons[i],false);
        view_.SetVisible(kIcons[i],false);
    }
    const auto label=[&](std::string_view name,float x,float y,float width,std::uint32_t colour){
        // Copy a scalar label, not the rich-text hover panel (it owns a
        // formatter and cannot be cloned by ControlPageView).
        view_.CopyControl("guaishuliang",name,"Root");
        // The copied monster counter uses a bitmap-only digit font. These
        // labels include Chinese names and need the original system font.
        view_.SetSystemTextFont(name,18);
        view_.SetTextFormatting(name,0,2);
        view_.SetTextColour(name,colour);
        view_.SetSize(name,{width,26.f});
        view_.SetPosition(name,{x,y});
        view_.SetVisible(name,false);
        view_.SetInputBlocker(name,false);
    };
    for(unsigned i=0;i<extraHp.size();++i)label(extraHp[i],16.f,88.f+26.f*i,344.f,0xffadefffu);
    for(std::size_t i=0;i<kEnemyHp.size();++i)
          label(kEnemyHp[i],16.f,172.f+26.f*static_cast<float>(i),308.f,0xffffdaa0u);
    extended_=true;
}
void RmlCombatSequence::Refresh(portable::CombatStartOwner& start,const DialogManagerState& settings) {
    const auto actors=CollectSequence(start);
    Refresh(actors,settings.Word(4u));
    const bool enemies=start.Roster().EnemyHud();
    if(enemies)EnsureExtendedHud();
    if(!extended_)return;
    auto& registry=start.Registry();
    auto show=[&](std::string_view key,const std::string& text) {
        view_.SetText(key,text);
        view_.SetInputBlocker(key,false);
        view_.SetVisible(key,true);
    };
    for(auto label:extraHp)view_.SetVisible(label,false);
    for(const auto& actor:actors.players)if(actor.slot>=3u) {
        auto& player=registry.Player(actor.address);
        // Native portraits have their own nameplate. Guests may share
        // portraits, so retain their user-defined identities on the HUD.
        if(!player.Guest())continue;
        show(extraHp.at(actor.slot-3u),player.RoleData().texts[0]+
              "  "+pal4::portable::i18n::Tr("rml.stat.hp")+" "+std::to_string(player.CurrentStat(7u))+"/"+std::to_string(player.Stat(0u))+
              "  "+pal4::portable::i18n::Tr("rml.stat.mp")+" "+std::to_string(player.CurrentStat(9u))+ "  "+pal4::portable::i18n::Tr("rml.stat.tp")+" "+std::to_string(player.CurrentStat(8u)));
    }
    std::array<bool,6> seen{};
    if(enemies)for(const auto& actor:actors.monsters) {
        auto& monster=registry.Monster(actor.address);
        const auto* field=monster.BaseProperties().Find("MA_NAME");
        const auto* name=field?std::get_if<std::string>(field):nullptr;
        const auto prefix=name&&!name->empty()?*name:pal4::portable::i18n::Trf("combat.enemy_slot",{std::to_string(actor.slot+1u)});
        show(kEnemyHp.at(actor.slot),prefix+"  "+std::to_string(monster.CurrentStat(7u))+"/"+
             std::to_string(monster.Stat(0u)));
        seen[actor.slot]=true;
    }
    for(std::size_t i=0;i<seen.size();++i)if(!seen[i])view_.SetVisible(kEnemyHp[i],false);
}
void RmlCombatSequence::Refresh(const NativeCombatSequence& actors,std::uint32_t display_mode) {
    const auto validate=[](const auto& list,std::uint32_t slots){
        std::set<std::uint32_t> used;
        for(const auto& item:list)
            if(!item.address || item.slot>=slots || !std::isfinite(item.progress) || !used.insert(item.slot).second)
                throw std::invalid_argument("invalid Combat stage sequence actor");
    };
    validate(actors.players,6u);validate(actors.monsters,6u);
    std::set<std::uint32_t> used;
    for(const auto& item:actors.all_monsters)
        if(!item.address || !used.insert(item.address).second)
            throw std::invalid_argument("invalid Combat sequence count roster");
    SequenceRuntime runtime(view_,assets_,images_,actors,display_mode);
    CombatConsoleWindow::Refresh(kConsole,runtime);
    if(extended_)for(unsigned i=9;i<kIcons.size();++i)view_.SetVisible(kIcons[i],false);
    for(const auto& actor:actors.players)if(actor.slot>=3u) {
        EnsureExtendedHud();
        runtime.DrawExtra(actor);
    }
}
}
