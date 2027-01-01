#include "core/characters/player_magic_learning.h"
#include "core/characters/party_magic_query.h"
#include "core/saves/game_save_snapshot.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player_manager_owned_state_restore.h"
#include "core/characters/player_manager_save.h"
#include "core/session/game_services.h"
#include <algorithm>
#include "core/characters/magic_refund.h"
#include "core/characters/study_rules.h"
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
namespace rules=pal4::mods::rules;
enum class Policy { deny, early, lower, invalid };
Policy policy=Policy::deny;
unsigned budgets{},offers{};
bool Bound(std::string_view name) noexcept {return name==study::api;}
bool Decide(std::string_view name,std::string_view op,std::span<const rules::Input> fields,
            std::span<const rules::Output> outputs) noexcept {
    if(!Bound(name) || outputs.size()!=1)return false;
    if(op=="studyAllowance" && fields.size()==2){
        ++budgets;
        outputs[0].value=policy==Policy::invalid?0.5:policy==Policy::lower?0:20;
        return true;
    }
    if(op=="studyAdmission" && fields.size()==10){
        ++offers;
        outputs[0].value=policy==Policy::invalid?2:policy==Policy::deny?0:1;
        return true;
    }
    return false;
}
struct ScopedPolicy {
    rules::Dispatcher previous{rules::dispatch};
    ScopedPolicy(){rules::dispatch={Bound,Decide};}
    ~ScopedPolicy(){rules::dispatch=previous;}
};
Actor CaptureActor(){
    const Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};Actor a;
    a.frames.push_back({-1,identity});a.palettes.push_back({0,identity});a.mesh.vertices.resize(3);
    a.influences.resize(3,{{0,0,0,0},{1,0,0,0}});a.clips.push_back({"C01",1.f,{}});return a;
}
std::uint32_t Field(const OriginalTable& t,const std::vector<RoleValue>& row,const char* name){
    const auto i=std::find_if(t.fields.begin(),t.fields.end(),[&](const auto& f){return f.name==name;});
    if(i==t.fields.end())throw std::runtime_error(std::string("missing Magic field ")+name);
    return std::get<std::uint32_t>(row.at(static_cast<std::size_t>(i-t.fields.begin())));
}
}
int main(int argc,char** argv) try {
    const bool secondLevel=argc==4 && std::string_view(argv[3])=="--level-two";
    if(argc!=3 && !secondLevel)
        throw std::invalid_argument("usage: player_magic_learning_original_tests GAME_DATA GAME_ROOT [--level-two]");
    const auto db=ReadOriginalDatabasePackage(argv[1]);const auto source=ReadOriginalPlayerData(db);
    const auto save=ReadGameSaveSnapshot(argv[2],0,db.properties,source.equipment);
    PlayerRoster players;players.Prepare(source.roles,source.upgrades,[](std::string_view){return CaptureActor();});
    RestorePlayerManagerOwnedState(save.after_inventory.player_manager,players);
    RestorePlayerManagerProgress(save.after_inventory.player_manager,players);
    const auto& table=db.combat_tables.at("Magic");pal4::MagicDbSkillRecord skill;
    for(const auto& row:table.rows)if(Field(table,row,"FELEMENTS")==0){
        skill.key=Field(table,row,"ID");skill.category=Field(table,row,"FELEMENTS");
        skill.threshold_3c=Field(table,row,"NEED_POINT");skill.minimum_total_40=Field(table,row,"NEED_TOTAL_USED_POINT");break;}
    Check(skill.key && skill.threshold_3c,"first Water record missing");
    PlayerMagicLearning learning(players);Check(!PartyHasMasteredMagic(players),"save0 already mastered");
    std::ostringstream trace;GameServices services(trace);services.check_magic_mastered=[&]{return PartyHasMasteredMagic(players);};
    const ScriptCall query{161,0,{}};
    Check(!std::get<bool>(services.Invoke({{},query}).value),"service 161 initially reports mastery");
    const auto before=players.Slots()[0].combat_source.State();const auto remaining=learning.Remaining(0);
    std::cout<<"skill="<<skill.key<<" threshold="<<skill.threshold_3c<<" before="<<remaining<<'\n';
    // The cold M01 regression slot is one level later than the original
    // five-point save. Never infer the expected balance from the live result.
    if(secondLevel)Check(before.current[55]==2,"expected the level-two fixture");
    Check(remaining==(secondLevel?6:5) && before.base[31]==0 && before.current[31]==0,
          "save0 Water baseline differs");
    const auto points=learning.Points(0,skill.category);
    Check(points.available==remaining && points.remaining==remaining && points.invested==0,
          "Magic page point totals disagree with the original save");
    Check(learning.Learn(0,skill),"first Water spell was not learned");
    Check(learning.Remaining(0)==remaining-static_cast<std::int32_t>(skill.threshold_3c),"remaining point mismatch");
    const auto spent=learning.Points(0,skill.category);
    Check(spent.available==points.available && spent.invested==static_cast<std::int32_t>(skill.threshold_3c) &&
          spent.remaining==points.remaining-spent.invested,"Magic page point totals did not reflect learning");
    auto state=players.Slots()[0].combat_source.State();
    Check(state.base[31]==before.base[31]+skill.threshold_3c && state.current[31]==before.current[31]+skill.threshold_3c,"Water property mismatch");
    Check(PartyHasMasteredMagic(players),"service 161 collection did not change");
    Check(std::get<bool>(services.Invoke({{},query}).value),"service 161 did not report mastery");
    const auto collections=players.Slots()[0].combat_source.Collections();
    Check(std::find(collections.indexed[0].begin(),collections.indexed[0].end(),skill.key)!=collections.indexed[0].end(),"learned ID missing");
    Check(std::find(collections.properties[0].begin(),collections.properties[0].end(),
        std::array<std::uint32_t,2>{skill.key,skill.threshold_3c})!=collections.properties[0].end(),"spent point record missing");
    pal4::MagicDbSkillRecord other;
    for(const auto& row:table.rows)if(Field(table,row,"FELEMENTS")==1){
        other.key=Field(table,row,"ID");other.category=1;other.threshold_3c=Field(table,row,"NEED_POINT");break;}
    Check(other.key && other.threshold_3c && !learning.Learn(0,other),"insufficient points did not reject actual Fire spell");
    Check(players.Slots()[0].combat_source.Collections()==collections,"insufficient points changed collections");
    bool rejected=false;try{(void)learning.Learn(0,skill);}catch(const std::logic_error&){rejected=true;}
    Check(rejected && learning.Remaining(0)==remaining-static_cast<std::int32_t>(skill.threshold_3c),"repeat click charged points");
    (void)players.AdjustHealth(0,0);state=players.Slots()[0].combat_source.State();
    Check(state.base[31]==before.base[31]+skill.threshold_3c && state.current[31]==before.current[31]+skill.threshold_3c,"health refresh lost Water");
    Check(players.Slots()[0].combat_source.Collections()==collections,"health refresh lost collections");
    Check(PartyHasMasteredMagic(players),"health refresh lost party mastery");
    std::array<PlayerSavedOwnerState,4> owners;
    for(unsigned i=0;i<4;++i){const auto& p=players.Slots()[i];owners[i]={p.combat_source.Role(),p.combat_source.Collections(),p.mine_skill_words,p.inventory_enabled};}
    players.RestoreSavedOwnerState(owners);
    Check(players.Slots()[0].combat_source.Collections()==collections,"owner restore lost collections");
    Check(players.Slots()[0].inventory_enabled==owners[0].inventory_enabled,"owner restore lost membership");
    Check(PartyHasMasteredMagic(players),"owner restore lost mastery");
    PlayerEquipment equipment(players,source.equipment);equipment.Add(0,3586);
    Check(!equipment.Instances().empty(),"original equipment was not acquired");
    state=players.Slots()[0].combat_source.State();
    Check(state.base[31]==before.base[31]+skill.threshold_3c,"equipment refresh lost Water base");
    Check(state.current[31]==players.Slots()[0].progress.effective.elements[0],"equipment refresh lost current Water");
    Check(players.Slots()[0].combat_source.Collections()==collections && PartyHasMasteredMagic(players),"equipment refresh lost mastery");
    const auto otherPlayer=players.Slots()[1].combat_source.Collections();
    Check(!learning.Refund(4,31) && !learning.Refund(0,32) && !learning.Refund(0,0),"invalid refund accepted");
    auto corrupt=owners;
    corrupt[0].collections.properties[4].push_back({999u,51u});
    players.RestoreSavedOwnerState(corrupt);
    Check(!learning.Refund(0,31) && players.Slots()[0].combat_source.Collections()==corrupt[0].collections,
          "late ledger validation partially refunded earlier schools");
    players.RestoreSavedOwnerState(owners);
    Check(learning.Refund(0,31) && learning.Remaining(0)==remaining,"refund did not restore entitlement");
    const auto refunded=players.Slots()[0].combat_source.State();
    auto expected=collections;
    for(unsigned i=0;i<5;++i){
        expected.properties[i].clear();expected.indexed[i].clear();
        Check(!refunded.base[31+i] && refunded.current[31+i]==state.current[31+i]-state.base[31+i],
              "refund removed equipment contribution");
    }
    Check(players.Slots()[0].combat_source.Collections()==expected &&
          players.Slots()[1].combat_source.Collections()==otherPlayer && !PartyHasMasteredMagic(players),
          "refund changed a stunt, another player, or left a spell");
    Check(learning.Refund(0,31) && learning.Remaining(0)==remaining && learning.Learn(0,skill),
          "refund repeated entitlement or prevented relearning");
    const std::array live{skill};
    Check(learning.RefundInvestments(0,31,live) && learning.Remaining(0)==remaining,"catalog refund");
    auto savedRefund=owners;
    savedRefund[0].collections=players.Slots()[0].combat_source.Collections();
    players.RestoreSavedOwnerState(savedRefund);
    Check(savedRefund[0].collections==expected && !PartyHasMasteredMagic(players),"saved reset changed skills");
    Check(learning.RefundInvestments(0,31,live) && learning.Remaining(0)==remaining,"ledger replay");
    {
        ScopedPolicy installed;
        const auto unchanged=players.Slots()[0].combat_source.Collections();
        Check(learning.Points(0,0).available==20 && budgets==1,"allowance recomputed in one quote");
        Check(!learning.Learn(0,skill) && offers==1 && budgets==2 &&
              players.Slots()[0].combat_source.Collections()==unchanged,"refused click mutated state");
        auto gated=skill;
        gated.minimum_total_40=999;
        policy=Policy::invalid;
        Check(learning.Remaining(0)==remaining && !learning.Learn(0,gated),"bad numeric policy bypassed fallback");
        policy=Policy::early;
        const auto n=budgets;
        Check(learning.Learn(0,gated) && budgets==n+1,"changed prerequisite or one-shot quote failed");
        Check(learning.Remaining(0)==20-static_cast<int>(skill.threshold_3c),"provider changed charge");
        const auto retained=players.Slots()[0].combat_source.Collections();
        policy=Policy::lower;
        Check(learning.Remaining(0)==-static_cast<int>(skill.threshold_3c) &&
              players.Slots()[0].combat_source.Collections()==retained,"switch cleared an existing lesson");
        Check(!learning.Learn(0,other),"overdraft permitted");
        Check(learning.RefundInvestments(0,31,live) && learning.Remaining(0)==0 &&
              players.Slots()[0].combat_source.Collections()==unchanged,"lower allowance lost original ledger");
    }
    Check(learning.Remaining(0)==remaining,"restoring original budget failed");
    Check(learning.Learn(0,skill),"cannot relearn");
    // A valid >50-point lesson and a free spell on a character with innate
    // Water and equipment. Plan the same operation as the signed UI.
    auto high=live;
    high[0].threshold_3c=51;
    auto data=state;
    data.base[31]=58;data.current[31]=63;
    PlayerCollections journal;
    journal.properties[0].push_back({skill.key,51u});
    journal.indexed[0]={skill.key,skill.key+1};
    MagicRefundPlan plan;
    Check(!plan.prepare(31,50,data,journal,high),"more spent than earned");
    Check(!plan.prepare(31,60,data,journal,live),"forged debit");
    journal.properties[4].push_back({skill.key,1});
    Check(!plan.prepare(31,60,data,journal,high),"wrong school accepted");
    journal.properties[4].clear();
    journal.properties[0].push_back({skill.key,0u});
    Check(!plan.prepare(31,60,data,journal,high),"duplicate debit");
    journal.properties[0].pop_back();
    Check(plan.prepare(31,60,data,journal,high),"valid high debit rejected");
    plan.apply(data,journal);
    Check(data.base[31]==7 && data.current[31]==12 && journal.properties[0].empty() &&
          journal.indexed[0].size()==1 && journal.indexed[0].front()==skill.key+1,"free skill or innate element lost");
    std::cout<<"remaining="<<learning.Remaining(0)<<" water="<<state.base[31]<<" mastered=1\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
