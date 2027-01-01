#include "battle_framework.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>
#include <stdexcept>

namespace pal4::mods {
namespace {
using Doc=nlohmann::json;
void require(bool valid,const char* why){if(!valid)throw std::invalid_argument(why);}
int number(const Doc& src,const char* key,int lo,int hi,int fallback){
    if(!src.contains(key))return fallback;
    const auto& value=src.at(key);
    require(value.is_number_integer() && value>=lo && value<=hi,"invalid battle integer");
    return value.get<int>();
}
bool valid_text(const std::string& s){
    return !s.empty() && s.size()<=96 && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;});
}
void fields(const Doc& src,std::initializer_list<std::string_view> keys){
    require(src.is_object(),"expected battle object");
    for(const auto& [key,_]:src.items())
        if(std::find(keys.begin(),keys.end(),std::string_view(key))==keys.end())
            throw std::invalid_argument("unknown battle field: "+key.substr(0,80));
}
}
#include "battle_effects.inc"
#include "battle_snapshot.inc"
BattleRules ParseBattleFramework(std::string_view text){
    require(!text.empty() && text.size()<=65536,"battle rules size");
    std::vector<std::set<std::string>> seen;
    const auto doc=Doc::parse(text,[&](int depth,Doc::parse_event_t e,Doc& v){
        require(depth<8,"battle rules depth");
        if(e==Doc::parse_event_t::object_start)seen.emplace_back();
        if(e==Doc::parse_event_t::key)require(seen.back().insert(v.get<std::string>()).second,"duplicate battle field");
        if(e==Doc::parse_event_t::object_end)seen.pop_back();
        return true;
    });
    fields(doc,{"format","schedule","escape","automatic","maxTurns","skills","tactical","positions","rating","skip","ai","effects"});
    require(number(doc,"format",1,1,0)==1,"unknown battle format");
    BattleRules rules;
    parse_effects(doc,rules);
    auto schedule=doc.value("schedule","timeline");
    require(schedule=="timeline" || schedule=="round","invalid battle schedule");
    rules.rounds=schedule=="round";
    rules.escape=doc.value("escape",false);
    rules.automatic=doc.value("automatic",false);
    rules.tactical=doc.value("tactical",false);
    rules.max_turns=number(doc,"maxTurns",1,4096,1024);
    rules.skip=doc.value("skip",false);
    for(const auto* key:{"positions","rating"})if(doc.contains(key)){
        const auto& rows=doc.at(key);
        const bool rating=std::string_view(key)=="rating";
        auto& dest=rating?rules.rating:rules.positions;
        require(rows.is_array() && !rows.empty() && rows.size()<=(rating?8u:128u),"invalid table size");
        for(auto& n:rows){
            require(n.is_number_integer() && n>0 && n<=(rating?4096:400),"invalid table entry");
            require(!rating || dest.empty() || dest.back()<n.get<int>(),"unordered rating");
            dest.push_back(n.get<int>());
        }
    }
    const auto& list=doc.at("skills");
    require(list.is_array() && list.size()<=32,"invalid skills");
    std::set<std::string> ids;
    for(const auto& row:list){
        fields(row,{"id","name","target","power","cost","status","duration","link","apply","dispel","effectOnly"});
        BattleSkill s;
        s.id=row.at("id").get<std::string>();
        s.name=row.at("name").get<std::string>();
        s.target=row.at("target").get<std::string>();
        s.status=row.value("status","none");
        require(valid_text(s.id) && valid_text(s.name) && ids.insert(s.id).second,"invalid skill identity");
        require(s.target=="enemy" || s.target=="ally" || s.target=="self" || s.target=="down","invalid target");
        require(s.status=="none" || (s.target=="enemy" && (s.status=="poison" || s.status=="stun")),"invalid effect");
        s.power=number(row,"power",1,1000,100);
        s.cost=number(row,"cost",0,1000000,0);
        s.duration=number(row,"duration",1,8,1);
        if(row.contains("link")){
            const auto& link=row.at("link");
            fields(link,{"skill","cost","power","window"});
            s.partnerSkill=link.at("skill").get<std::string>();
            require(valid_text(s.partnerSkill),"missing link skill");
            s.partnerCost=number(link,"cost",0,1000000,0);
            s.partnerPower=number(link,"power",1,1000,100);
            s.window=number(link,"window",0,1000000,1000000);
        }
        parse_skill_effects(row,rules,s);
        rules.skills.push_back(std::move(s));
    }
    for(const auto& s:rules.skills)require(s.partnerSkill.empty() || ids.contains(s.partnerSkill),"unknown link skill");
    return rules;
}
BattleFramework::BattleFramework(std::string_view text,std::vector<BattleUnit> units,Policy policy)
    :rules_(ParseBattleFramework(text)),units_(std::move(units)),policy_(std::move(policy)){
    require(policy_ && !units_.empty() && units_.size()<=128,"invalid battle participants");
    std::set<std::string> ids;
    std::size_t side[2]{};
    for(auto& u:units_){
        positions_.push_back(side[u.enemy]++);
        require(!u.id.empty() && ids.insert(u.id).second && !u.name.empty(),"invalid battle identity");
        require(u.hp>=0 && u.hp<=u.max_hp && u.max_hp>0 && u.mp>=0 && u.mp<=u.max_mp &&
                u.attack>=0 && u.defense>=0 && u.speed>=0,"invalid battle stats");
        u.effects.clear();u.guarding=false;u.stun=u.poison=0;
        int rate=policy_("initiative",std::max(1,u.speed));
        require(rate>=1 && rate<=1000000,"invalid battle initiative");
        initiative_.push_back(rate);
        due_.push_back(rules_.rounds?0:1000000/rate);
    }
    check_outcome();
    require(outcome_==BattleOutcome::Playing,"expected two living sides");
    select();
}
void BattleFramework::event(std::size_t target,std::string kind,int amount){
    require(events_.size()<131072,"battle event budget exhausted");
    events_.push_back({turn_,actor_,target,std::move(kind),amount});
}
void BattleFramework::check_outcome(){
    bool party=false,foe=false;
    for(const auto& u:units_)if(u.hp>0)(u.enemy?foe:party)=true;
    if(!party)outcome_=BattleOutcome::Defeat;
    else if(!foe)outcome_=BattleOutcome::Victory;
}
int BattleFramework::rating()const{
    if(outcome_!=BattleOutcome::Victory)return 0;
    return 1+static_cast<int>(std::count_if(rules_.rating.begin(),rules_.rating.end(),
        [&](int t){return turn_<=static_cast<std::size_t>(t);}));
}
std::uint64_t BattleFramework::period(std::size_t i)const{
    return rules_.rounds?1:1000000/initiative_.at(i);
}
std::size_t BattleFramework::partner(const BattleSkill& skill)const{
    const auto now=due_[actor_]-period(actor_);
    std::size_t best=units_.size();
    for(std::size_t i=0;i<units_.size();++i){
        const auto& u=units_[i];
        if(i==actor_ || u.enemy!=units_[actor_].enemy || !u.hp || u.stun || u.mp<skill.partnerCost ||
           due_[i]>now+skill.window || (!u.skills.empty() &&
           std::find(u.skills.begin(),u.skills.end(),skill.partnerSkill)==u.skills.end()))continue;
        if(best==units_.size() || due_[i]<due_[best])best=i;
    }
    return best;
}
void BattleFramework::select(){
    while(outcome_==BattleOutcome::Playing){
        require(turn_<static_cast<std::size_t>(rules_.max_turns),"battle turn budget exhausted");
        ++turn_;
        actor_=units_.size();
        for(std::size_t i=0;i<units_.size();++i)if(units_[i].hp>0 &&
            (actor_==units_.size() || due_[i]<due_[actor_] ||
              (due_[i]==due_[actor_] && initiative_[i]>initiative_[actor_])))actor_=i;
        auto& u=units_.at(actor_);
        due_[actor_]+=period(actor_);
        u.guarding=false;
        event(actor_,"ready");
        if(u.poison){
            --u.poison;
            const int amount=std::min(u.hp,std::max(1,u.max_hp/10));
            u.hp-=amount;event(actor_,"poison",amount);
            if(!u.hp){down(actor_);check_outcome();continue;}
        }
        const bool blocked=trigger(actor_,"start");
        if(!u.hp){check_outcome();continue;}
        if(!u.stun && !blocked)break;
        if(u.stun){--u.stun;event(actor_,"stun");}
        finish_turn();check_outcome();
    }
}
std::vector<std::size_t> BattleFramework::targets(BattleCommand cmd,std::size_t index) const{
    if(outcome_!=BattleOutcome::Playing)return {};
    const auto& u=units_.at(actor_);
    if(cmd==BattleCommand::Escape)return allowEscape_ && rules_.escape && !u.enemy ? std::vector<std::size_t>{actor_}:std::vector<std::size_t>{};
    if(cmd==BattleCommand::Guard)return {actor_};
    bool ally=false,down=false;
    if(cmd==BattleCommand::Swap){
        std::vector<std::size_t> result;
        if(!rules_.positions.empty())for(std::size_t i=0;i<units_.size();++i)
            if(i!=actor_ && units_[i].enemy==u.enemy && units_[i].hp>0)result.push_back(i);
        return result;
    }
    if(cmd==BattleCommand::Skill){
        if(index>=rules_.skills.size())return {};
        const auto& s=rules_.skills[index];
        if(s.cost>u.mp || (!u.skills.empty() && std::find(u.skills.begin(),u.skills.end(),s.id)==u.skills.end()))return {};
        if(!s.partnerSkill.empty() && partner(s)==units_.size())return {};
        if(s.target=="self")return {actor_};
        down=s.target=="down";
        ally=s.target=="ally" || down;
    }else if(cmd!=BattleCommand::Attack)return {};
    std::vector<std::size_t> ids;
    for(std::size_t i=0;i<units_.size();++i)
        if((units_[i].hp==0)==down && (u.enemy==units_[i].enemy)==ally)ids.push_back(i);
    return ids;
}
void BattleFramework::apply(BattleAction action){
    auto& a=units_.at(actor_);
    auto& b=units_.at(action.target);
    if(action.command==BattleCommand::Escape){event(actor_,"escape");outcome_=BattleOutcome::Escape;return;}
    if(action.command==BattleCommand::Swap){
        std::swap(positions_[actor_],positions_[action.target]);
        event(action.target,"swap",int(positions_[actor_]));
    }else if(action.command==BattleCommand::Guard){a.guarding=true;event(actor_,"guard");}
    else {
        const auto* skill=action.command==BattleCommand::Skill?&rules_.skills.at(action.skill):nullptr;
        if(skill){a.mp-=skill->cost;event(action.target,skill->id,skill->cost);}
        const bool heal=a.enemy==b.enemy;
        auto raw=std::int64_t(stat(actor_,true))*(skill?skill->power:100)/100;
        if(skill && !skill->partnerSkill.empty()){
            const auto i=partner(*skill);
            auto& other=units_.at(i);
            other.mp-=skill->partnerCost;
            raw+=std::int64_t(stat(i,true))*skill->partnerPower/100;
            due_[i]=std::max(due_[i],due_[actor_]-period(actor_))+period(i);
            event(i,"link."+skill->partnerSkill,skill->partnerCost);
        }
        if(positions_[actor_]<rules_.positions.size())raw=raw*rules_.positions[positions_[actor_]]/100;
        if(!heal){raw-=stat(action.target,false)/2;if(b.guarding)raw/=2;}
        int amount=skill && skill->effectOnly?0:policy_("impact",static_cast<int>(std::clamp<std::int64_t>(raw,1,INT32_MAX)));
        require(amount>=0,"negative battle impact");
        amount=std::min(amount,heal?b.max_hp-b.hp:b.hp);
        const bool revive=!b.hp && heal && amount;
        b.hp+=heal?amount:-amount;
        if(revive){
            due_[action.target]=due_[actor_]-period(actor_)+period(action.target);
            b.poison=b.stun=0;event(action.target,"revive",amount);
        }
        if(!skill || !skill->effectOnly)event(action.target,heal?"heal":"hit",amount);
        if(!b.hp)down(action.target);
        if(!heal && amount){
            if(b.hp)trigger(action.target,"hurt",amount);
            if(a.hp)trigger(actor_,"hit");
        }
        if(b.hp && skill){
            if(skill->status!="none"){
                (skill->status=="poison"?b.poison:b.stun)=skill->duration;
                event(action.target,"apply."+skill->status,skill->duration);
            }
            attach(action.target,*skill);
        }
    }
    finish_turn();check_outcome();select();
}
void BattleFramework::act(BattleAction action){
    const auto valid=targets(action.command,action.skill);
    require(std::find(valid.begin(),valid.end(),action.target)!=valid.end(),"invalid battle command or target");
    auto units=units_;auto due=due_;auto positions=positions_;
    const auto size=events_.size(),turn=turn_,actor=actor_;
    try {apply(action);}
    catch(...){
        units_=std::move(units);due_=std::move(due);positions_=std::move(positions);events_.resize(size);
        turn_=turn;actor_=actor;outcome_=BattleOutcome::Playing;
        throw;
    }
}
void BattleFramework::auto_turn(){
    require(outcome_==BattleOutcome::Playing,"battle is over");
    if(!rules_.ai.empty()){act(decide());return;}
    const auto& actor=units_.at(actor_);
    const auto percent=[](int n,int maximum){return maximum?int(std::int64_t(n)*100/maximum):0;};
    const int context=percent(actor.hp,actor.max_hp) | (percent(actor.mp,actor.max_mp)<<7) |
        (int(actor.enemy)<<14) | (int(actor_)<<15) | (int(units_.size()-1)<<22);
    const int choice=policy_("choose",rules_.tactical?context:0);
    if(rules_.tactical && choice==-1){act({BattleCommand::Guard,actor_});return;}
    require(choice>=0 && (rules_.tactical || choice<256),"invalid AI command");
    const int selected=choice&255;
    const auto target=static_cast<std::size_t>(choice>>8);
    if(rules_.tactical && selected==255 && target){act({BattleCommand::Swap,target-1});return;}
    require(static_cast<std::size_t>(selected)<=rules_.skills.size(),"invalid AI skill index");
    BattleAction cmd{BattleCommand::Attack};
    if(selected>0 && !targets(BattleCommand::Skill,selected-1).empty()){
        cmd.command=BattleCommand::Skill;cmd.skill=selected-1;
    }
    const auto valid=targets(cmd.command,cmd.skill);
    require(!valid.empty(),"no battle targets");
    cmd.target=target?target-1:*std::min_element(valid.begin(),valid.end(),[&](auto i,auto j){return units_[i].hp<units_[j].hp;});
    act(cmd);
}
void BattleFramework::commit(const Commit& apply_result){
    require(outcome_!=BattleOutcome::Playing && !committed_ && !committing_ && apply_result,"invalid battle commit");
    committing_=true;
    struct Reset{bool& value;~Reset(){value=false;}} reset{committing_};
    const int result=static_cast<int>(outcome_);
    require(policy_("settle",result)==result,"battle settlement vetoed");
    apply_result(outcome_,units_);
    committed_=true;
}
}
