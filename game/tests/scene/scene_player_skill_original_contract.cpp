#include "core/scene/arena_source.h"
#include "core/combat/combat_skill_system_owner.h"
#include "core/saves/game_save_snapshot.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player_manager_owned_state_restore.h"
#include "core/characters/player_manager_save.h"
#include "core/scene/scene_player_skill_execution.h"
#include "core/base/random_number_generator.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace pal4::portable {
void TestOriginalScenePlayerScalar(CombatSkillSystemOwner&,PlayerRoster&,std::uint32_t);
}

int main(int argc,char** argv) try {
    using namespace pal4::portable;
    if(argc!=3)throw std::invalid_argument("usage: scene_player_skill_original_contract GAME_DATA GAME_ROOT");
    const auto database=ReadOriginalDatabasePackage(argv[1]);
    const auto player_data=ReadOriginalPlayerData(database);
    const auto combat_data=ReadOriginalCombatData(database);
    const auto save=ReadGameSaveSnapshot(argv[2],0,database.properties,player_data.equipment);
    ArenaSource source(argv[1]);PlayerRoster players;
    players.Prepare(player_data.roles,player_data.upgrades,[&](std::string_view model){
        return source.ReadOriginalActorResource("gamedata\\PALActor\\"+std::string(model)+"\\",model,{},true);
    });
    RestorePlayerManagerOwnedState(save.after_inventory.player_manager,players);
    RestorePlayerManagerProgress(save.after_inventory.player_manager,players);
    const auto output=std::filesystem::temp_directory_path()/
        ("pal4-scene-skill-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!std::filesystem::create_directory(output))throw std::runtime_error("cannot create skill output directory");
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code error;std::filesystem::remove_all(path,error);}} cleanup{output};
    pal4::RandomNumberGenerator random;
    CombatSkillSystemOwner skills(combat_data,random,output,[]{return 123u;});
    (void)skills.Construct();
    ScenePlayerSkillPropertyHost host(players,0u);
    const auto before=host.ReadProperties();
    TestOriginalScenePlayerScalar(skills,players,0u);
    if(host.ReadProperties().words!=before.words)throw std::logic_error("Scene Player skill fixture did not restore properties");
    skills.Destroy();
    std::cout<<"original Scene Player Skill7605 and Skill7400 passed; properties restored\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
