#include "ui/game/ui_i18n.h"
#include "battle_session.h"
#include "core/mods/battle_director.h"
#include "core/mods/director_stock.h"
#include "core/combat/combat_actor_effect_owner.h"
#include "core/effects/effect_playback.h"
#include "core/effects/battle_look.h"
#include "core/saves/layer_namespaces.h"
#include "app/mods/battle_items.h"
#include "app/mods/reward_bridge.h"
#include "core/combat/guest_source.h"
#include "app/mods/modal_view_live.h"
#include "core/combat/combat_task_queue.h"
#include "core/combat/battle_session.h"
#include "core/combat/battle_flow.h"
#include "core/combat/combat_target_command_owner.h"
#include "core/combat/combat_attack_actions.h"
#include "core/combat/combat_magic_actions.h"
#include "core/combat/combat_stunt_actions.h"
#include "core/combat/combat_property_actions.h"
#include "core/combat/combat_miss_actions.h"
#include "app/combat/live_battle.h"
#include "content_provider.h"
#include "dev_provider.h"
#include "party_bridge.h"
#include "p0_bridge.h"
#include "core/mods/party.h"
#include "core/mods/battle_framework.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_stage_entry.h"
#include "core/combat/system_owner.h"
#include "core/combat/quick_end.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>

namespace pal4::mods {
namespace {
using Doc=nlohmann::json;
using Live=sdl_game::ChapterCombatLiveBattleInputs;
using Quick=portable::ChapterCombatQuickEnd;
using C=BattleCommand;
using Key=BattleInput;
using std::to_string;

template<class Model>
BattleUnit unit(Model& model,std::string id,std::string name,bool enemy){
    const auto hp=std::max(0,model.CurrentStat(7)),mp=std::max(0,model.CurrentStat(9));
    return {std::move(id),std::move(name),enemy,hp,std::max({1,hp,model.Stat(0)}),
            mp,std::max(mp,model.Stat(2)),std::max(1,model.Stat(3)),
            std::max(0,model.Stat(4)),std::max(1,model.Stat(5)),{}};
}

struct PassiveReader final:ViewBattleReader {
    Live& in;
    std::uint32_t epoch{};
    explicit PassiveReader(Live& inputs):in(inputs) {
        static thread_local std::uint32_t serial{};
        epoch=++serial;
        battleViewReader=this;
    }
    ~PassiveReader()override{if(battleViewReader==this)battleViewReader=nullptr;}
    ViewBattleFrame read()const override{
        ViewBattleFrame result;
        if(!requestBattleView || !battle || !flow || in.queue.IsDispatching())return result;
        result.encounter=epoch;
        result.phase=in.system.Frame().phase;
        auto* stage=in.start.StageEntry();
        if(!stage || result.phase<1 || result.phase>6)return result;
        auto& registry=in.start.Registry();
        for(auto token:stage->PlayerStage())if(registry.Contains(token)){
            auto& player=registry.Player(token);
            result.partyHp.emplace(token,player.CurrentStat(7));
            result.partyOrder.push_back(token);
            result.roles.emplace(token,player.RoleId());
        }
        for(auto token:stage->Stage())if(registry.Contains(token))
            result.enemyHp.emplace(token,registry.Monster(token).CurrentStat(7));

        auto& reactions=battle->Reactions();
        for(const auto& entry:in.queue.Observe()){
            if(entry.ready || !entry.enabled || !result.contains(entry.actor))continue;
            const auto task=entry.task;
            if(reactions.Owns(task)){
                // The queue used the owning domain's Identity(): quick and
                // animated wounded tasks do not have the same operand order.
                result.append(entry.actor,{},reactions.IsWounded(task));
                continue;
            }
            auto aim=battle->Attacks().ViewAction(task);
            if(!aim)aim=flow->Magic().ViewAction(task);
            if(!aim)aim=flow->Stunt().ViewAction(task);
            if(!aim)if(auto* items=flow->Property())aim=items->ViewAction(task);
            result.append(entry.actor,aim,false);
        }
        auto& cursor=battle->Targets();
        const auto source=cursor.SelectionActor();
        const auto target=source ? cursor.CurrentTarget() : 0u;
        result.finish(control ? control() : 0u,source,
                      target && result.contains(target) && cursor.IsValidTarget(target) ? target : 0u);
        return result;
    }
};

class Session final:public BattlePort {
    Live& in_;
    Quick& ending_;
    TextContent source_;
    std::optional<BattleFramework> game_;
    std::vector<BattleUnit> original_;
    std::vector<std::uint32_t> players_;
    std::optional<Party> checkpoint_;
    std::uint64_t party_revision_{},content_revision_{contentRevision};
    std::vector<PartyCharacter> party_;
    std::vector<BattleLabel> labels_;
    std::optional<Key> pending_;
    BattleAction action_;
    int enemies_{};
    bool closed_{},automatic_{},escape_{},used_item_{};
    float timer_{};

#include "app/mods/battle_director.inc"
    void restore() noexcept {
        releaseCues();
        // Never resurrect an old party after a new package set was mounted.
        if(checkpoint_ && ActiveParty().revision()==party_revision_)ActiveParty()=std::move(*checkpoint_);
        checkpoint_.reset();
        closed_=true;
    }
    void check_generation()const{
        const auto progress=Doc::parse(DevRequest(R"({"op":"progress"})"));
        if(progress.at("generation")!=source_.generation)throw std::runtime_error("battle generation changed");
    }
    int policy(std::string_view handler,int value)const{
        const auto message=Doc{{"op","service.call"},{"api","battle.framework"},
            {"owner",source_.package},{"handler",handler},{"value",value}};
        const auto reply=Doc::parse(DevRequest(message.dump()));
        if(reply.contains("error"))throw std::runtime_error(reply.at("error").dump());
        if(reply.at("generation")!=source_.generation)throw std::runtime_error("stale battle response");
        return reply.at("result").get<int>();
    }
    std::string decide(std::string_view handler,std::string_view snapshot){
        auto frame=Doc::parse(snapshot);
        const auto message=Doc{{"op","service.json"},{"api","battle.framework"},{"version","^1.0.0"},
            {"owner",source_.package},{"handler",handler},{"value",std::move(frame)}};
        const auto reply=Doc::parse(DevRequest(message.dump()));
        if(reply.contains("error"))throw std::runtime_error(reply.at("error").dump());
        if(reply.at("generation")!=source_.generation || reply.at("provider")!=source_.package)
            throw std::runtime_error("stale battle AI response");
        const auto& result=reply.at("result");
        in_.log<<"battle.framework snapshot turn="<<game_->turn()<<" actor="<<game_->actor()
               <<" units="<<game_->units().size()<<" handler="<<handler<<" bytes="<<snapshot.size()<<'\n';
        return result.dump();
    }
    void open(){
        auto* stage=in_.start.StageEntry();
        if(!stage || stage->Stage().empty() || stage->PlayerStage().empty())
            throw std::runtime_error("battle roster not ready");
        auto& registry=in_.start.Registry();
        players_=stage->PlayerStage();
        for(auto token:players_){
            auto& p=registry.Player(token);
            const auto& name=p.RoleData().texts[0];
            auto row=unit(p,p.Guest()?p.Guest()->key:"player:"+to_string(p.RoleId()),name.empty()?portable::i18n::Trf("vkmod.battle.role",{to_string(p.RoleId())}):name,false);
            if(p.Guest())row.skills=p.Guest()->skills;
            original_.push_back(std::move(row));
        }
        enemies_=static_cast<int>(stage->Stage().size());
        checkpoint_=ActiveParty();
        party_revision_=ActiveParty().revision();
        if(!DispatchPartyEvent("battle",enemies_))throw std::runtime_error("party battle event rejected");
        party_revision_=ActiveParty().revision();
        party_=ActiveParty().battle();
        for(const auto& p:party_){
            if(std::any_of(original_.begin(),original_.end(),[&](const auto& row){return row.id==p.id;}))continue;
            original_.push_back({p.id,p.name,false,p.hp,p.max_hp,p.mp,p.max_mp,p.attack,p.defense,p.speed,p.skills});
        }
        auto units=original_;
        ApplyBattleItems(units,in_.log);
        used_item_=party_revision_!=ActiveParty().revision();
        party_revision_=ActiveParty().revision();
        party_=ActiveParty().battle();
        escape_=!in_.system.Frame().alternate && !in_.system.Frame().force_normal;
        for(auto token:stage->Stage()){
            auto& m=registry.Monster(token);
            const auto* boss=m.BaseProperties().Find("IS_BOSS");
            if(!boss || !std::holds_alternative<std::uint32_t>(*boss) || std::get<std::uint32_t>(*boss))escape_=false;
            units.push_back(unit(m,"enemy:"+to_string(token),portable::i18n::Trf("vkmod.battle.enemy",{to_string(m.Id()),to_string(m.Slot()+1)}),true));
        }
        if(directed_){prepareDirector(std::move(units));return;}
        game_.emplace(source_.text,std::move(units),[this](auto handler,int value){return policy(handler,value);});
        automatic_=game_->rules().automatic || game_->rules().skip || in_.system.Frame().inactive;
        escape_=escape_ && game_->rules().escape;
        game_->set_decision([this](auto handler,auto frame){return decide(handler,frame);},escape_);
        in_.log<<"battle.framework open "<<source_.package<<" generation="<<source_.generation
               <<" players="<<players_.size()<<" guests="<<party_.size()<<" enemies="<<enemies_<<'\n';
        reset();
    }
    void reset(){
        action_={};
        const auto targets=game_->targets(C::Attack);
        if(!targets.empty())action_.target=targets.front();
    }
    void write_players(const std::vector<BattleUnit>& units){
        for(std::size_t i=0;i<players_.size();++i){
            auto& player=in_.start.Registry().Player(players_[i]);
            const auto& u=units.at(i);
            if(player.CurrentStat(9)!=u.mp && player.SetCurrentStat(9,u.mp)!=u.mp)
                throw std::runtime_error("battle MP write rejected");
            if(player.CurrentStat(7)!=u.hp && player.SetCurrentStat(7,u.hp)!=u.hp)
                throw std::runtime_error("battle HP write rejected");
        }
    }
    void settle(BattleOutcome outcome,const std::vector<BattleUnit>& units){
        if(outcome==BattleOutcome::Victory){
            for(std::size_t i=0;i<party_.size();++i){
                const auto it=std::find_if(units.begin(),units.end(),[&](const auto& u){return u.id==party_[i].id;});
                if(it==units.end())throw std::runtime_error("missing guest receipt");
                party_[i].hp=it->hp;party_[i].mp=it->mp;
            }
            ActiveParty().settle(party_);
            party_revision_=ActiveParty().revision();
            if(!DispatchPartyEvent("victory",enemies_))throw std::runtime_error("party victory event rejected");
            party_revision_=ActiveParty().revision();
        }else ActiveParty()=*checkpoint_;
        if(outcome!=BattleOutcome::Escape){
            try {
                if(used_item_ && outcome==BattleOutcome::Defeat){
                    auto loss=units;
                    for(std::size_t i=0;i<players_.size();++i){
                        loss[i].mp=std::min(loss[i].mp,original_[i].mp);
                        loss[i].hp=std::min(loss[i].hp,original_[i].hp);
                    }
                    write_players(loss);
                }else write_players(units);
                if(outcome==BattleOutcome::Victory)ManagedReward(directed_?rating_:game_->rating(),directed_?rounds_:int(game_->turn()),units);
            }
            catch(...) {write_players(original_);throw;}
        }
    }
    void handoff(BattleOutcome result){
        // The irreversible native boundary is last. Never retry an event or
        // start a second battle if native teardown itself reports a failure.
        checkpoint_.reset();closed_=true;
        releaseCues();
        in_.log<<(directed_?"battle.director":"battle.framework")<<" commit turns="<<(directed_?std::size_t(rounds_):game_->turn())<<" rating="<<(directed_?rating_:game_->rating())<<" result="<<int(result)<<'\n';
        if(result==BattleOutcome::Victory){
            in_.start.Roster().MarkManagedGuests();
            ending_.DispatchEvent("quick_end",0);
            CommitPartyProgress();
        }else{
            auto& memory=in_.system.Memory();
            const auto token=memory.Allocate(4u);
            struct Release {portable::ObjectMemory& mem;std::uint32_t token;~Release(){(void)mem.Free(token);}} release{memory,token};
            memory.WriteDword(token,result==BattleOutcome::Defeat?0u:2u);
            (void)in_.router.Dispatch("combat_over",token);
        }
    }
    void select(Key key){
        if(key==Key::Command)reset();
        if(key==Key::Swap){
            const auto ids=game_->targets(C::Swap);
            if(!ids.empty())action_={C::Swap,ids.front()};
        }
        if(key==Key::Guard)action_={C::Guard,game_->actor()};
        if(key==Key::Escape && escape_)
            action_={C::Escape,game_->actor()};
        if(key==Key::Skill){
            const auto count=game_->rules().skills.size();
            for(std::size_t n=0;n<count;++n){
                const auto i=(n+(action_.command==C::Skill?action_.skill+1:0))%count;
                const auto candidates=game_->targets(C::Skill,i);
                if(!candidates.empty()){action_={C::Skill,candidates.front(),i};break;}
            }
        }
        if(key==Key::Target){
            const auto candidates=game_->targets(action_.command,action_.skill);
            const auto it=std::find(candidates.begin(),candidates.end(),action_.target);
            if(!candidates.empty())action_.target=it==candidates.end() || it+1==candidates.end()?candidates.front():*(it+1);
        }
    }
    void draw(){
        labels_.clear();
        const auto& units=game_->units();
        const auto& actor=units.at(game_->actor());
        auto label=[&](std::string text,int x,int y,int width=365){
            labels_.push_back({std::move(text),x,y,width,32});
        };
        label(portable::i18n::Trf("vkmod.battle.turn",{to_string(game_->turn()),actor.name,source_.package}),36,38,735);
        for(bool enemy:{false,true}){
            std::vector<std::size_t> side;
            for(std::size_t i=0;i<units.size();++i)if(units[i].enemy==enemy)side.push_back(i);
            const auto focus=units[action_.target].enemy==enemy?action_.target:game_->actor();
            const auto found=std::find(side.begin(),side.end(),focus);
            const auto first=found==side.end()?0u:static_cast<unsigned>(found-side.begin())/7*7;
            for(unsigned r=0;r<7 && first+r<side.size();++r){
                const auto i=side[first+r];const auto& u=units[i];
                auto line=std::string(i==game_->actor()?"> ":i==action_.target?"* ":"")+u.name+"  "+to_string(u.hp)+"/"+to_string(u.max_hp);
                if(!game_->rules().positions.empty())line+=" #"+to_string(game_->position(i)+1)+" @"+to_string(game_->due(i));
                if(!u.hp)line+=portable::i18n::Tr("vkmod.battle.down");else if(u.guarding)line+=portable::i18n::Tr("vkmod.battle.guarded");else if(u.poison)line+=portable::i18n::Tr("vkmod.battle.poison");else if(u.stun)line+=portable::i18n::Tr("vkmod.battle.stun");
                if(!u.effects.empty()){
                    const auto& status=u.effects.front();
                    line+=" "+game_->rules().effects[status.definition].name+"×"+to_string(status.stacks)+"("+to_string(status.remaining)+")";
                    if(u.effects.size()>1)line+="+"+to_string(u.effects.size()-1);
                }
                label(line,u.enemy?425:36,82+32*int(r));
            }
        }
        std::string move=portable::i18n::Tr("vkmod.battle.attack");
        if(action_.command==C::Skill){
            const auto& skill=game_->rules().skills[action_.skill];move=skill.name+" (-"+to_string(skill.cost)+")";
        }else if(action_.command==C::Guard)move=portable::i18n::Tr("vkmod.battle.guard");
        else if(action_.command==C::Swap)move=portable::i18n::Tr("vkmod.battle.swap");
        else if(action_.command==C::Escape)move=portable::i18n::Tr("vkmod.battle.escape");
        label(portable::i18n::Trf("vkmod.battle.move",{to_string(actor.mp),move,units.at(action_.target).name}),36,358,720);
        for(auto it=game_->events().rbegin();it!=game_->events().rend();++it)if(it->kind!="ready"){
            label(units[it->actor].name+"   "+it->kind+"   "+units[it->target].name+"   "+to_string(it->amount),36,315,720);
            break;
        }
        auto button=[&](Key key,int col,int rowIndex,const std::string& text){
            labels_.push_back({"[ "+text+" ]",40+185*col,416+66*rowIndex,170,56,key,true});
        };
        if(!automatic_ && !actor.enemy){
            button(Key::Command,0,0,portable::i18n::Tr("vkmod.battle.attack"));button(Key::Skill,1,0,portable::i18n::Tr("vkmod.battle.skill"));
            button(Key::Target,2,0,portable::i18n::Tr("vkmod.battle.target"));button(Key::Guard,3,0,portable::i18n::Tr("vkmod.battle.guard"));
            if(escape_)button(Key::Escape,0,1,portable::i18n::Tr("vkmod.battle.escape"));
            if(!game_->targets(C::Swap).empty())button(Key::Swap,2,1,portable::i18n::Tr("vkmod.battle.swap"));
            button(Key::Confirm,3,1,portable::i18n::Tr("vkmod.battle.confirm"));
        }
        button(Key::Cancel,1,1,portable::i18n::Tr("vkmod.battle.restore"));
    }
public:
    Session(Live& in,Quick& quick,TextContent source):in_(in),ending_(quick),source_(std::move(source)){
        if(battlePort)throw std::logic_error("nested battle framework");
        battlePort=this;
    }
    ~Session()override{battlePort=nullptr;restore();}
    void useDirector(director::Spec spec){spec_=std::move(spec);directed_=true;}
    const BattleBindings* bindings()const noexcept override{
        return directed_ && (!spec_.bindings.gamepad || !spec_.bindings.commands.empty())?&spec_.bindings:nullptr;
    }
    bool visible()const noexcept override{return !closed_ && (ready_ || game_.has_value());}
    const std::vector<BattleLabel>& labels()const noexcept override{return labels_;}
    void input(Key key)noexcept override{if(!pending_ || key==Key::Cancel)pending_=key;}
    bool advance(CombatSystemFrameState& state,float delta)override{
        if(closed_ || &state!=&in_.system.Frame())return false;
        if(state.phase<2 || state.phase>5){if(game_ || ready_)restore();return false;}
        std::optional<BattleOutcome> result;
        try{
            if(content_revision_!=contentRevision || (checkpoint_ && ActiveParty().revision()!=party_revision_))
                throw std::runtime_error("battle context changed");
            if(pending_==Key::Cancel){restore();in_.log<<"battle.framework cancel\n";return true;}
            if(directed_){
                if(!ready_){check_generation();open();}
                result=direct(delta);
                if(!result)return true;
            }else{
            if(!game_){check_generation();open();draw();return true;}
            const bool ai=automatic_ || game_->units().at(game_->actor()).enemy;
            const auto key=std::exchange(pending_,std::nullopt);
            timer_+=delta;
            if(ai && !game_->rules().skip && timer_<.35f)return true;
            if(!ai && !key)return true;
            check_generation();
            if(!ai && *key!=Key::Confirm){select(*key);draw();return true;}
            const auto first=game_->events().size();
            if(ai)game_->auto_turn();else game_->act(action_);
            timer_=0.f;
            for(std::size_t i=first;i<game_->events().size();++i){
                const auto& e=game_->events()[i];
                in_.log<<"battle.framework event "<<e.turn<<' '<<e.actor<<' '<<e.kind<<' '<<e.target<<' '<<e.amount<<'\n';
            }
            if(game_->outcome()==BattleOutcome::Playing){reset();draw();return true;}
            game_->commit([this](auto result,const auto& units){settle(result,units);});
            result=game_->outcome();
            }
        }catch(const std::exception& e){
            restore();in_.log<<"battle.framework rollback "<<e.what()<<'\n';return true;
        }
        handoff(*result);
        return true;
    }
};
}
std::unique_ptr<BattlePort> OpenBattleSession(Live& in,Quick& end){
    if(auto route=GetContent("battle/director")){
        try{
            auto spec=director::parse(Doc::parse(route->text));
            bool enabled=true;
            if(!spec.enabledBy.empty() || !spec.gamepadBy.empty() || !spec.bindings.commands.empty()){
                const auto status=Doc::parse(DevRequest(R"({"op":"status"})"));
                director::require(status.at("generation")==route->generation &&
                    status.at("lock").at("resources").at("battle/director")==route->package,"stale director");
                const auto& lock=status.at("lock");
                enabled=director::configure(spec,lock.at("settings").value(route->package,Doc::object()));
                for(const auto& [key,_]:lock.at("resources").items())if(key.starts_with("combat/rate/")){
                    std::erase_if(spec.bindings.commands,[](const auto& b){
                        return b.first.starts_with("Pad.lb+") || b.first.starts_with("Pad.rb+");
                    });
                    break;
                }
            }
            if(enabled){
                auto result=std::make_unique<Session>(in,end,std::move(*route));
                result->useDirector(std::move(spec));
                return result;
            }
        }catch(const std::exception& e){in.log<<"battle.director disabled "<<e.what()<<'\n';}
    }
    auto file=GetContent("battle/framework");
    if(!file){
        if(requestBattleView && !battleViewReader)return std::make_unique<PassiveReader>(in);
        return {};
    }
    return std::make_unique<Session>(in,end,std::move(*file));
}
}
