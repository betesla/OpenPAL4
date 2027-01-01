// Included inside pal4::mods. Effects are scoped to one battle/framework:
// no save references, script pointers or cross-provider id lookup.
namespace {
void parse_effects(const Doc& doc,BattleRules& rules){
    if(doc.contains("ai")){
        rules.ai=doc.at("ai").get<std::string>();
        require(valid_text(rules.ai),"invalid battle AI handler");
    }
    if(!doc.contains("effects"))return;
    const auto& list=doc.at("effects");
    require(list.is_array() && list.size()<=32,"invalid battle effects");
    std::set<std::string> known;
    for(const auto& row:list){
        fields(row,{"id","name","duration","maxStacks","refresh","trigger","hp","mp","attack","defense",
                    "reflect","skip","dispellable"});
        auto& e=rules.effects.emplace_back();
        e.id=row.at("id").get<std::string>();e.name=row.value("name",e.id);
        require(valid_text(e.id) && valid_text(e.name) && known.insert(e.id).second &&
                e.id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==e.id.npos &&
                e.id!="poison" && e.id!="stun","invalid effect identity");
        e.duration=number(row,"duration",1,255,1);
        e.maxStacks=number(row,"maxStacks",1,32,1);
        e.refresh=row.value("refresh",true);
        e.dispellable=row.value("dispellable",true);
        e.trigger=row.value("trigger","start");
        require(e.trigger=="start" || e.trigger=="end" || e.trigger=="hurt" || e.trigger=="hit","invalid effect trigger");
        e.hp=number(row,"hp",-1000000,1000000,0);
        e.mp=number(row,"mp",-1000000,1000000,0);
        e.attack=number(row,"attack",-1000000,1000000,0);
        e.defense=number(row,"defense",-1000000,1000000,0);
        e.reflect=number(row,"reflect",0,100,0);
        e.skip=row.value("skip",false);
        require(e.hp || e.mp || e.attack || e.defense || e.reflect || e.skip,"empty battle effect");
    }
}
void parse_skill_effects(const Doc& row,const BattleRules& rules,BattleSkill& skill){
    for(const auto* key:{"apply","dispel"})if(row.contains(key)){
        auto& into=std::string_view(key)=="apply"?skill.apply:skill.dispel;
        const auto& list=row.at(key);
        require(list.is_array() && !list.empty() && list.size()<=8,"invalid effect list");
        for(const auto& name:list){
            const auto it=std::find_if(rules.effects.begin(),rules.effects.end(),[&](const auto& e){return e.id==name.get<std::string>();});
            require(it!=rules.effects.end(),"undeclared effect");
            const auto index=std::size_t(it-rules.effects.begin());
            require(std::find(into.begin(),into.end(),index)==into.end(),"duplicate effect");
            into.push_back(index);
        }
    }
    skill.effectOnly=row.value("effectOnly",false);
    require(!skill.effectOnly || (skill.target!="down" && !row.contains("power") &&
            (!skill.apply.empty() || !skill.dispel.empty())),"invalid effect-only skill");
}
}

int BattleFramework::stat(std::size_t index,bool attack)const{
    const auto& u=units_[index];
    std::int64_t n=attack?u.attack:u.defense;
    for(const auto& s:u.effects){
        const auto& e=rules_.effects[s.definition];
        n+=std::int64_t(attack?e.attack:e.defense)*s.stacks;
    }
    return static_cast<int>(std::clamp<std::int64_t>(n,0,INT32_MAX));
}
void BattleFramework::down(std::size_t target){
    auto& u=units_[target];
    event(target,"down");
    for(const auto& s:u.effects)event(target,"clear."+rules_.effects[s.definition].id,s.stacks);
    u.effects.clear();
}
void BattleFramework::attach(std::size_t target,const BattleSkill& skill){
    auto& effects=units_[target].effects;
    const auto find=[&](std::size_t id){
        return std::find_if(effects.begin(),effects.end(),[&](const auto& s){return s.definition==id;});
    };
    for(auto id:skill.dispel){
        auto it=find(id);
        if(it==effects.end())continue;
        const auto& e=rules_.effects[id];
        if(!e.dispellable){event(target,"resist."+e.id);continue;}
        event(target,"dispel."+e.id,it->stacks);effects.erase(it);
    }
    for(auto id:skill.apply){
        const auto& e=rules_.effects[id];
        auto it=find(id);
        if(it==effects.end()){
            effects.push_back({id,actor_,turn_,1,e.duration});
            event(target,"apply."+e.id,1);
        }else{
            const int prior=it->stacks;
            it->stacks=std::min(e.maxStacks,prior+1);
            it->source=actor_;
            if(e.refresh){it->remaining=e.duration;it->applied=turn_;}
            event(target,(prior!=it->stacks?"stack.":e.refresh?"refresh.":"capped.")+e.id,it->stacks);
        }
    }
}
bool BattleFramework::trigger(std::size_t target,std::string_view phase,int damage){
    auto& u=units_[target];
    bool blocked=false;
    for(const auto& s:u.effects){
        const auto& e=rules_.effects[s.definition];
        if(phase=="start" && e.skip){blocked=true;event(target,"skip."+e.id,s.stacks);}
        if(phase=="hurt" && e.reflect && damage && units_[actor_].hp){
            auto& a=units_[actor_];
            const auto loss=static_cast<int>(std::min<std::int64_t>(a.hp,std::int64_t(damage)*std::min(100,e.reflect*s.stacks)/100));
            a.hp-=loss;event(actor_,"reflect."+e.id,loss);
            if(!a.hp)down(actor_);
        }
        if(e.trigger!=phase)continue;
        auto delta=[&](int& current,int limit,int change,const char* kind){
            if(!change)return;
            const auto next=int(std::clamp<std::int64_t>(std::int64_t(current)+change*s.stacks,0,limit));
            event(target,kind+e.id,next-current);current=next;
        };
        delta(u.mp,u.max_mp,e.mp,"mp.");
        delta(u.hp,u.max_hp,e.hp,"hp.");
        if(!u.hp){down(target);return true;}
    }
    return blocked;
}
void BattleFramework::finish_turn(){
    auto& u=units_[actor_];
    if(!u.hp || u.effects.empty())return;
    trigger(actor_,"end");
    for(auto it=u.effects.begin();it!=u.effects.end();){
        if(it->applied==turn_ || --it->remaining>0){++it;continue;}
        event(actor_,"expire."+rules_.effects[it->definition].id,it->stacks);
        it=u.effects.erase(it);
    }
}
