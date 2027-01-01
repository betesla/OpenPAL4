// Shared, immutable JSON ABI for JS and Wasm. All references are local
// indices, valid only for the checked turn. Never truncate participants.
void BattleFramework::set_decision(Decision decide,bool allowEscape){
    decision_=std::move(decide);allowEscape_=allowEscape;
}
std::string BattleFramework::snapshot()const{
    require(outcome_==BattleOutcome::Playing,"no active turn");
    auto rows=Doc::array(),skills=Doc::array(),history=Doc::array();
    for(std::size_t i=0;i<units_.size();++i){
        const auto& u=units_[i];
        auto states=Doc::array();
        for(const auto& s:u.effects)states.push_back({{"id",rules_.effects[s.definition].id},
            {"source",s.source},{"remaining",s.remaining},{"stacks",s.stacks}});
        rows.push_back({{"index",i},{"id",u.id},{"name",u.name},{"enemy",u.enemy},
            {"hp",u.hp},{"maxHp",u.max_hp},{"mp",u.mp},{"maxMp",u.max_mp},{"guarding",u.guarding},
            {"attack",stat(i,true)},{"defense",stat(i,false)},{"speed",u.speed},
            {"poison",u.poison},{"stun",u.stun},{"effects",std::move(states)},{"skills",u.skills},
            {"initiative",initiative_[i]},{"position",positions_[i]},{"due",due_[i]}});
    }
    for(std::size_t i=0;i<rules_.skills.size();++i){
        const auto& s=rules_.skills[i];
        auto add=Doc::array(),remove=Doc::array();
        for(auto id:s.apply)add.push_back(rules_.effects[id].id);
        for(auto id:s.dispel)remove.push_back(rules_.effects[id].id);
        skills.push_back({{"id",s.id},{"cost",s.cost},{"power",s.power},{"target",s.target},
            {"status",s.status},{"duration",s.duration},{"effectOnly",s.effectOnly},
            {"apply",std::move(add)},{"dispel",std::move(remove)},{"targets",targets(BattleCommand::Skill,i)}});
    }
    for(auto i=events_.size()>8?events_.size()-8:0;i<events_.size();++i){
        const auto& e=events_[i];
        history.push_back({{"turn",e.turn},{"actor",e.actor},{"target",e.target},{"kind",e.kind},{"amount",e.amount}});
    }
    const Doc value={{"format",1},{"turn",turn_},{"actor",actor_},{"units",std::move(rows)},
        {"schedule",rules_.rounds?"round":"timeline"},{"skills",std::move(skills)},
        {"attack",targets(BattleCommand::Attack)},{"swap",targets(BattleCommand::Swap)},
        {"escape",!targets(BattleCommand::Escape).empty()},{"events",std::move(history)}};
    auto bytes=value.dump();
    require(bytes.size()<=65536,"battle snapshot exceeds JSON ABI");
    return bytes;
}
BattleAction BattleFramework::decide()const{
    require(bool(decision_),"missing structured battle AI");
    const auto value=snapshot();
    const auto reply=decision_(rules_.ai,value);
    require(!reply.empty() && reply.size()<=2048,"battle action size");
    const auto doc=Doc::parse(reply);
    fields(doc,{"turn","actor","command","target","skill"});
    require(number(doc,"turn",1,4096,0)==int(turn_) &&
            number(doc,"actor",0,127,-1)==int(actor_),"stale AI action");
    const auto command=doc.at("command").get<std::string>();
    BattleAction a;
    if(command=="attack")a.command=BattleCommand::Attack;
    else if(command=="guard")a.command=BattleCommand::Guard;
    else if(command=="escape")a.command=BattleCommand::Escape;
    else if(command=="swap")a.command=BattleCommand::Swap;
    else if(command=="skill")a.command=BattleCommand::Skill;
    else throw std::invalid_argument("unknown AI command");
    if(a.command==BattleCommand::Skill){
        const auto it=std::find_if(rules_.skills.begin(),rules_.skills.end(),
            [&](const auto& s){return s.id==doc.at("skill").get<std::string>();});
        require(it!=rules_.skills.end(),"unknown AI skill");
        a.skill=std::size_t(it-rules_.skills.begin());
    }else require(!doc.contains("skill"),"unexpected AI skill");
    const auto target=number(doc,"target",0,127,-1);
    require(target>=0,"missing AI target");
    a.target=static_cast<std::size_t>(target);
    return a; // act() revalidates legality including costs, downed targets and links.
}
