#pragma once
#include "core/scene/native_arena_signpost_actor.h"
#include "core/objects/native_base_object_memory.h"
#include "core/resources/native_pk_file_manager_runtime.h"
#include "core/session/native_pal_game_iv_texture_storage.h"
#include "core/scene/native_gob_clump_asset.h"
#include "core/scene/native_gob_animation_binding.h"
#include "core/scene/native_scene_gob_catalog.h"
#include "core/objects/native_game_object_animation_lifecycle.h"
#include <rwcore.h>
#include <rpworld.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace pal4::test {
inline void VerifyNativeArenaSnareActor(const std::filesystem::path& root){
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    struct Directory {
        std::filesystem::path prior=std::filesystem::current_path();
        ~Directory(){std::filesystem::current_path(prior);}
    } directory;
    std::filesystem::current_path(root);
    NativePalGameIVTextureStorage game([](std::uint32_t dictionary){
        (void)RwTexDictionaryDestroy(reinterpret_cast<RwTexDictionary*>(dictionary));
    });
    (void)game.Construct();
    NativePkFileManagerRuntime packages;std::array<std::uint32_t,20> filesystem{};
    filesystem[10]=0x1010u;
    const auto manager=packages.InitializePackFileManager();
    packages.ProcessPackFiles(manager,reinterpret_cast<std::uint32_t>(filesystem.data()));
    const auto scripts=packages.LoadedPackageCount();
    NativeBaseObjectMemory memory;
    {
        NativeArenaSignpostActor first(memory,game,packages,root),second(memory,game,packages,root);
        first.LoadSnare(0u);second.LoadSnare(1u);
        first.SetRestartFlag(0u);second.SetRestartFlag(0u);
        check(first.Clump()&&second.Clump()&&first.Clump()!=second.Clump(),"OM05 actors own distinct original clumps");
        check(first.AnimationLength()>.1f&&second.AnimationLength()==first.AnimationLength(),"original OM05 TAB/ANM has a playable clip");
        check(first.AnimationTime()==0.f&&second.AnimationTime()==0.f,"original first clip starts at zero without GOB pause flags");
        first.Update(.05f);
        check(std::abs(first.AnimationTime()-.05f)<.0001f&&second.AnimationTime()==0.f,"actor update must target its own animation");
        second.Update(.025f);
        check(std::abs(first.AnimationTime()-.05f)<.0001f&&std::abs(second.AnimationTime()-.025f)<.0001f,"two original actors retain independent interpolators");
        first.Update(first.AnimationLength()+1.f);
        check(std::abs(first.AnimationTime()-first.AnimationLength())<.0001f,"source restart0 clamps at animation completion");
        first.SetPosition({12.f,3.f,-7.f});first.SetYaw(90.f);
        const auto* position=RwMatrixGetPos(RwFrameGetLTM(RpClumpGetFrame(first.Clump())));
        check(std::abs(position->x-12.f)<.001f&&std::abs(position->y-3.f)<.001f&&std::abs(position->z+7.f)<.001f,"OM05 resource transform uses the actual SDK frame");
        first.Close();first.Close();
        second.Update(.025f);
        check(std::abs(second.AnimationTime()-.05f)<.0001f,"retiring one actor must retain the other actor clip");
        second.Close();
        check(!memory.OutstandingAllocations()&&packages.LoadedPackageCount()==scripts,"OM05 records/names/clips and script scope retire");
    }
    {
        NativeArenaSignpostActor marker(memory,game,packages,root);marker.Load(1u);marker.Update(.1f);
        check(marker.Clump()&&marker.AnimationLength()==0.f,"M001 still has no synthetic animation");
        marker.Close();check(!memory.OutstandingAllocations(),"M001 cleanup after shared loader extraction");
    }
    {
        NativeSceneGobCatalog catalog;check(catalog.Load(root,"M20","1Y"),"actual M20 night catalog");
        const auto record=std::find_if(catalog.Records().begin(),catalog.Records().end(),[](const auto& r){return r.name=="MO002";});
        check(record!=catalog.Records().end(),"actual missing-ANM source record");
        NativeGobClumpAsset model;check(model.Load(root,record->resource_dir,record->model),"actual M20 night model remains readable");
        class Lifecycle final:public NativeGameObjectAnimationLifecycle {
        public:
            using NativeGameObjectAnimationLifecycle::NativeGameObjectAnimationLifecycle;
            std::uint32_t FindHierarchy(std::uint32_t)override{throw std::logic_error("partial load has no hierarchy");}
            void ProcessAnimationData(GameObjectEmbeddedAnimationState&,std::uint32_t,std::int32_t)override{throw std::logic_error("partial load has no playback");}
        } lifecycle(memory);
        GameObjectEmbeddedAnimationState state{};(void)GameObjectEmbeddedAnimation::InitializeState(state,0u,lifecycle);
        NativeGobAnimationBinding partial(state,model,memory);
        check(partial.Load(record->model)&&partial.Bound()&&!partial.AnimationLoadError().empty(),"real absent ANM retains partial records in raw embedded loader");
        check(state.words[2]&&!state.words[1]&&!state.words[3]&&!state.words[19]&&model.Clump(),"raw load retains model/records without imposing GOB pause1");
        check(!partial.AdvanceFrame(.1f),"partial animation safely declines playback");
        partial.Release();partial.Release();(void)GameObjectEmbeddedAnimation::CleanupState(state,lifecycle);
        check(!memory.OutstandingAllocations(),"real partial raw animation releases its TAB/records");
    }
    packages.Shutdown();game.Destroy();
    std::cout<<"Actual OM05: two distinct clumps, original TAB/ANM, independent receiver/time, restart0 completion, transform, idempotent release and zero allocations; M001 absent-TAB and actual M20 missing-ANM raw-state regressions passed. No skill input/arena timer/visual parity claimed.\n";
}
}
