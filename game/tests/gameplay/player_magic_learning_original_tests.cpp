#include "core/characters/player_magic_learning.h"
#include "core/characters/party_magic_query.h"
#include "core/saves/game_save_snapshot.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player_manager_owned_state_restore.h"
#include "core/characters/player_manager_save.h"
#include "core/session/game_services.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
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
    if(argc!=3)throw std::invalid_argument("usage: player_magic_learning_original_tests GAME_DATA GAME_ROOT");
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
    Check(remaining==5 && before.base[31]==0 && before.current[31]==0,"save0 Water baseline differs");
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
    std::cout<<"remaining="<<learning.Remaining(0)<<" water="<<state.base[31]<<" mastered=1\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
