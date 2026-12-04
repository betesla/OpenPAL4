#pragma once
#include "core/scene/native_arena_skill_manager_owner.h"
#include "core/objects/native_game_arena_manager_owner.h"
#include "core/effects/native_effect_scene_session.h"
#include "core/scene/native_world_asset.h"
#include "core/scene/native_scene_gob_assets.h"
#include "core/scene/native_minimap_manager_owner.h"
#include "core/characters/native_player_transform_runtime.h"
#include "core/compat/native_rw_dict_schema_runtime.h"
#include "core/resources/native_pk_file_manager_runtime.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/characters/player_manager_object.h"
#include "native_particle_probe_camera.h"
#include <iostream>

namespace pal4::test {
inline void VerifyNativeArenaSkillActions(const std::filesystem::path& root){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    struct Directory {std::filesystem::path previous=std::filesystem::current_path();~Directory(){std::filesystem::current_path(previous);}} directory;
    std::filesystem::current_path(root);
    NativeWorldAsset world;check(world.LoadArenaSection(root,"M01","1"),"actual M01 skill component world");
    NativeGameArenaManagerOwner arena;(void)arena.Construct();
    // Explicit component composition: a constructed native arena borrows the
    // actual source world. Player positions are fixture values, not a save restore.
    auto& state=*reinterpret_cast<GameWorldObjectState*>(arena.Address());
    state.words[4]=reinterpret_cast<unsigned>(world.World());state.words[12]=1u;
    struct Detach {GameWorldObjectState& state;~Detach(){state.words[4]=0u;state.words[12]=0u;}} detach{state};
    NativePalGameIVTextureStorage game([](unsigned p){(void)RwTexDictionaryDestroy(reinterpret_cast<RwTexDictionary*>(p));});(void)game.Construct();
    NativePkFileManagerRuntime packages;std::array<unsigned,20> filesystem{};filesystem[10]=0x1010u;
    packages.ProcessPackFiles(packages.InitializePackFileManager(),reinterpret_cast<unsigned>(filesystem.data()));
    check(packages.LoadAllScripts()!=0u,"actual scene skill resource packages");
    NativeParticleProbeCamera camera;camera.Begin();(void)camera.EndPixels();
    NativeEffectSceneSession effects(root,packages);effects.BindCamera(reinterpret_cast<unsigned>(camera.camera));effects.BindArena(arena.Address());
    NativeBaseObjectMemory objects_memory;NativeRwDictSchemaRuntime schema;NativePlayerTransformRuntime transforms;
    NativeSceneGobAssets objects;
    check(objects.Load(root,"M01","1",transforms,objects_memory,schema,packages,effects.GobEffects()),"actual M01 GOB skill discovery objects");
    NativeMinimapManagerOwner map;check(map.Initialize(root),"actual M01 map manager");map.BindSceneObjects(objects);
    check(map.LoadScene(root,"M01","1"),"actual M01 skill map with original layers");
    PlayerManagerObjectState players{};
    for(unsigned i=0;i<4;++i)players.Word((i*0xb14u+0xa48u)/4u)=i;
    auto& skills=effects.ArenaSkills();auto& memory=skills.Storage();const auto manager=skills.Address();
    struct Retire {
        NativeArenaSkillManagerOwner& skills;
        ~Retire(){try{skills.Clear();skills.UnbindSignpostActors();}catch(...){}}
    } retire{skills};
    std::vector<std::string> sounds;
    skills.BindSignpostActors(game,packages,root,players);
    skills.BindPlayerActions({objects.ManagerAddress(),[&](bool treasure,bool enabled){map.UpdateSkillDiscovery(objects,treasure,enabled);},[&](std::string_view file){sounds.emplace_back(file);}});
    const auto count=[&](unsigned group){
        const auto p=map.Address();for(auto g=*reinterpret_cast<unsigned*>(p+4u);g!=*reinterpret_cast<unsigned*>(p+8u);g+=20u)
            if(*reinterpret_cast<unsigned*>(g)==group)return (*reinterpret_cast<unsigned*>(g+12u)-*reinterpret_cast<unsigned*>(g+8u))/4u;
        return 0u;
    };
    check(count(2u)==0u&&count(3u)==0u,"source discovery groups start empty");
    for(unsigned action=0;action<4;++action){
        check(skills.HandlePlayerAction(action)==1u,"native original skill action result");
        const auto begin=memory.ReadDword(manager+4u),end=memory.ReadDword(manager+8u);
        check((end-begin)/4u==action+1u,"actual skill first-array insertion/growth");
        const auto record=memory.ReadDword(end-4u);
        check(memory.ReadDword(record+4u)==action,"actual canonical skill action tag");
        if(action==0u)check(memory.ReadDword(record+32u)&&skills.SnareActorCount()==1u,"actual manager owns OM05");
        if(action==1u)check(count(3u)>0u,"actual source treasure icon creation");
        if(action==2u)check(memory.ReadDword(record+36u)&&memory.ReadDword(record+40u),"actual enthrall effect handle");
        if(action==3u)check(count(2u)>0u,"actual source ore icon creation");
    }
    const auto treasures=count(3u),ores=count(2u);
    check(sounds==std::vector<std::string>{"WF032.wav","WF033.wav","WF034.wav","WF035.wav"},"original four action sound requests");
    skills.UpdateSceneSkills(9.9f);check((memory.ReadDword(manager+8u)-memory.ReadDword(manager+4u))/4u==4u,"skills remain before ten seconds");
    skills.UpdateSceneSkills(.2f);
    check(memory.ReadDword(manager+8u)==memory.ReadDword(manager+4u)&&!count(2u)&&!count(3u),"actual source discovery icons and records retire at original duration");
    skills.UpdateSceneSkills(1.1f);check(!skills.SnareActorCount(),"actual manager fades/deletes OM05");
    skills.Clear();skills.UnbindSignpostActors();
    objects.CleanupScene(game);objects.Clear();check(!objects_memory.OutstandingAllocations(),"actual discovery source object cleanup");
    map.Destroy();check(!map.OutstandingAllocations(),"actual discovery map cleanup");
    effects.ReleaseArenaEffects();effects.UnbindArena();
    std::cout<<"Actual four arena skill services: OM05, source treasure icons="<<treasures<<", ore icons="<<ores<<", enthrall, insertion growth, original sound requests, ten-second expiry and fade passed. Component player/arena composition; no UI input or all-skill visual parity claimed.\n";
}
}
