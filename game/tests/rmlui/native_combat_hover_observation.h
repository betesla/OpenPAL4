#pragma once
#include "core/combat/native_combat_mouse_targets.h"
#include "core/combat/native_combat_roster_targets.h"
#include "core/scene/native_camera_screen_projection.h"
#include <rwcore.h>
#include <rpworld.h>
#include <optional>
#include <vector>
#include <cmath>
namespace pal4::rmlui::test {
// Observe real rendered geometry and use the production read-only nearest-hit
// query to choose an ordinary pointer coordinate. Never dispatch tooltip events
// or change battle/selection state on behalf of the smoke driver.
inline std::optional<std::array<float,2>> CombatHoverPoint(NativeCombatMouseTargets& mouse,
    NativeCombatRosterTargets& actors,CameraDataState& camera,std::uint32_t wanted){
    struct Samples{CameraDataState& camera;std::vector<std::array<float,2>> pixels;} samples{camera,{}};
    auto* clump=reinterpret_cast<RpClump*>(actors.ActorClumpAddress(wanted));if(!clump)return {};
    RpClumpForAllAtomics(clump,[](RpAtomic* atomic,void* data){
        auto& samples=*static_cast<Samples*>(data);auto* geometry=RpAtomicGetGeometry(atomic);
        if(!geometry||!RpGeometryGetNumMorphTargets(geometry))return atomic;
        const auto* vertices=RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geometry,0));
        const auto* triangles=RpGeometryGetTriangles(geometry);if(!vertices||!triangles)return atomic;
        auto* matrix=RwFrameGetLTM(RpAtomicGetFrame(atomic));const auto count=RpGeometryGetNumTriangles(geometry);
        const auto stride=count>80?count/80:1;
        for(int i=0;i<count;i+=stride){RwV3d local{},world{};
            for(const auto v:triangles[i].vertIndex){local.x+=vertices[v].x/3.f;local.y+=vertices[v].y/3.f;local.z+=vertices[v].z/3.f;}
            (void)RwV3dTransformPoint(&world,&local,matrix);const auto pixel=ProjectNativeCameraScreen(samples.camera,{world.x,world.y,world.z});
            if(std::isfinite(pixel[0])&&std::isfinite(pixel[1])&&pixel[0]>=0&&pixel[0]<800&&pixel[1]>=0&&pixel[1]<600)samples.pixels.push_back({std::round(pixel[0]),std::round(pixel[1])});
        }return atomic;
    },&samples);
    for(const auto& pixel:samples.pixels)if(mouse.FindNearest(pixel)==wanted)return pixel;
    return {};
}
}
