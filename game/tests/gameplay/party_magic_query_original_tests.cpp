#include "core/characters/party_magic_query.h"
#include "core/saves/game_save_snapshot.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player_manager_owned_state_restore.h"
#include "core/session/system_ui.h"
#include "core/session/game_services.h"
#include "core/characters/native_player_field_schema.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
Actor CaptureActor(){
    const Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    Actor actor;actor.frames.push_back({-1,identity});actor.palettes.push_back({0,identity});
    actor.mesh.vertices.resize(3u);actor.influences.resize(3u,{{0u,0u,0u,0u},{1u,0u,0u,0u}});
    actor.clips.push_back({"C01",1.f,{}});return actor;
}
std::array<PlayerSavedOwnerState,4> CaptureOwners(const PlayerRoster& players){
    std::array<PlayerSavedOwnerState,4> owners;
    for(std::size_t i=0;i<owners.size();++i){const auto& slot=players.Slots()[i];
        owners[i]={slot.combat_source.Role(),slot.combat_source.Collections(),
                   slot.mine_skill_words,slot.inventory_enabled};}
    return owners;
}
}
int main(int argc,char** argv) try {
    if(argc!=3)throw std::invalid_argument("usage: party_magic_query_original_tests GAME_DATA GAME_ROOT");
    const auto database=ReadOriginalDatabasePackage(argv[1]);
    const auto source=ReadOriginalPlayerData(database);
    for(const auto slot:{0,3}){
        const auto save=ReadGameSaveSnapshot(argv[2],slot,database.properties,source.equipment);
        PlayerRoster players;players.Prepare(source.roles,source.upgrades,[](std::string_view){return CaptureActor();});
        RestorePlayerManagerOwnedState(save.after_inventory.player_manager,players);
        const auto schema=pal4::NativePlayerFieldSchema::Build();
        const auto member=std::find_if(schema.begin(),schema.end(),[](const auto& field){return field.slot_offset==0xb08u;});
        Check(member!=schema.end(),"membership field is absent from original schema");
        for(std::size_t index=0;index<4u;++index){
            const auto& saved=save.after_inventory.player_manager.roles[index];
            const auto field=std::find_if(saved.player_fields.begin(),saved.player_fields.end(),
                [&](const auto& value){return value.name==member->name;});
            Check(field!=saved.player_fields.end() && std::holds_alternative<std::int32_t>(field->value),"original membership field missing");
            Check(players.Slots()[index].inventory_enabled==(std::get<std::int32_t>(field->value)!=0),"saved party membership differs");
            Check(players.Slots()[index].combat_source.Collections().indexed==saved.host_server.values,"saved magic collections differ");
        }
        // Fixed original-save expectations, independent of the adapter's query.
        const bool expected=slot==3;
        Check(PartyHasMasteredMagic(players)==expected,"selected original save does not have expected mastery state");
        GameDataEntries entries;entries.InitializeCoreDefaults();SystemUiPermissions permissions(entries);
        std::ostringstream trace;GameServices services(trace);
        services.grant_magic=[&](bool first,bool second){permissions.GrantMagic(first,second);};
        services.check_magic_mastered=[&]{return PartyHasMasteredMagic(players);};
        const ScriptCall query{161,0,{}};
        Check(std::get<bool>(services.Invoke({{},query}).value)==expected,"service 161 did not forward party result");
        const ScriptCall grant{160,0,{true,true}};
        (void)services.Invoke({{},grant});
        Check(entries.Get(19)==1u && entries.Get(20)==1u,"grant magic did not set real permissions");
        Check(PartyHasMasteredMagic(players)==expected,"granting magic permission changed mastery");
        Check(std::get<bool>(services.Invoke({{},query}).value)==expected,"service 160 changed service 161 result");
        if(expected){
            auto owners=CaptureOwners(players);const auto original=owners;
            Check(std::none_of(players.Slots().begin(),players.Slots().end(),[](const auto& entry){return entry.active;}),
                  "save fixture unexpectedly entered a Scene");
            for(auto& owner:owners)owner.inventory_enabled=false;
            players.RestoreSavedOwnerState(owners);
            Check(!PartyHasMasteredMagic(players),"non-party learned magic was counted");
            players.RestoreSavedOwnerState(original);
            Check(PartyHasMasteredMagic(players),"restored party did not retain original learned magic");
            std::uint32_t real_skill{};
            for(const auto& owner:original)for(const auto& group:owner.collections.indexed)
                if(!group.empty() && !real_skill)real_skill=group.front();
            Check(real_skill!=0u,"original save did not provide a real magic entry");
            for(std::size_t group=0;group<5u;++group){
                owners=original;
                for(auto& owner:owners){owner.inventory_enabled=false;for(auto& values:owner.collections.indexed)values.clear();}
                owners[0].inventory_enabled=true;owners[0].collections.indexed[group].push_back(real_skill);
                players.RestoreSavedOwnerState(owners);
                Check(PartyHasMasteredMagic(players),"one of five magic categories was ignored");
            }
            players.RestoreSavedOwnerState(original);
        }
        std::cout<<"original_slot="<<slot<<" mastered="<<expected<<'\n';
    }
    PlayerRoster unprepared;bool rejected=false;
    try{(void)PartyHasMasteredMagic(unprepared);}catch(const std::logic_error&){rejected=true;}
    Check(rejected,"unprepared roster must be rejected");
    std::ostringstream trace;GameServices unbound(trace);const ScriptCall query{161,0,{}};
    rejected=false;try{(void)unbound.Invoke({{},query});}catch(const std::runtime_error&){rejected=true;}
    Check(rejected,"unbound service 161 must fail");
    return 0;
} catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
