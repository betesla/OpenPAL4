#pragma once
#include "core/characters/native_monster_info_reader.h"
#include "core/characters/native_monster_manager_owner.h"
#include "core/characters/native_monster_object_owner.h"
#include "core/scripting/native_script_player_position_runtime.h"
#include "core/scene/native_scene_evf_assets.h"
#include <algorithm>
#include <windows.h>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <stdexcept>

namespace pal4::rmlui::test {
struct StatusStorySource {std::string function,name;unsigned mode{};};
inline std::array<float,3> PrepareNativeStatusStoryCrossing(const std::filesystem::path& root,
    std::string_view area,unsigned actor,NativeScriptPlayerPositionRuntime& positions,
    NativeSceneEvfAssets& events) {
    if(!actor||!GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_STATUS_STORY",nullptr,0)||
        (area!="3"&&area!="2"))throw std::runtime_error("status source crossing requires explicit source route");
    const auto function=area=="3"?"func1006":"func1004";
    const NativeSceneEvfRecord* selected{};unsigned matches{};
    events.VisitRecords([&](unsigned address){
        const auto& state=*reinterpret_cast<const SceneEvfRecordState*>(address);
        const auto* record=events.FindByResource(state.words[16]);
        if(record&&record->kind==0u&&record->script_function==function){selected=record;++matches;}
        return true;
    });
    if(matches!=1||!selected)throw std::runtime_error("status route requires one actual source EVF");
    std::vector<std::array<float,3>> vertices;
    for(const auto& v:selected->Vertices()){
        const std::array p{std::bit_cast<float>(v.words[0]),std::bit_cast<float>(v.words[1]),std::bit_cast<float>(v.words[2])};
        if(std::find(vertices.begin(),vertices.end(),p)==vertices.end())vertices.push_back(p);
    }
    std::sort(vertices.begin(),vertices.end(),[](const auto& a,const auto& b){return a[1]<b[1];});
    if(vertices.size()!=4||vertices[2][1]-vertices[1][1]<10.f||vertices[1][1]-vertices[0][1]>10.f)
        throw std::runtime_error("status route EVF is not a source doorway");
    const auto dx=vertices[1][0]-vertices[0][0],dz=vertices[1][2]-vertices[0][2],length=std::hypot(dx,dz);
    if(length<1.f)throw std::runtime_error("status doorway bottom edge is degenerate");
    const std::array center{(vertices[0][0]+vertices[1][0])/2.f,(vertices[0][1]+vertices[1][1])/2.f+.6f,
                            (vertices[0][2]+vertices[1][2])/2.f};
    const auto x=std::bit_cast<float>(*reinterpret_cast<const unsigned*>(actor+172u));
    const auto z=std::bit_cast<float>(*reinterpret_cast<const unsigned*>(actor+180u));
    auto nx=dz/length,nz=-dx/length;if((x-center[0])*nx+(z-center[2])*nz<0){nx=-nx;nz=-nz;}
    const std::array goal{center[0]-12.f*nx,center[1],center[2]-12.f*nz};
    std::ofstream report(root/"runtime"/("status-source-crossing-"+std::string(area)+".json"));
    report<<std::setprecision(9)<<"{\"area\":"<<std::quoted(std::string(area))<<",\"source_event\":"<<std::quoted(selected->name)
          <<",\"source_function\":"<<std::quoted(selected->script_function)<<",\"bounded_doorway_positioning\":true,"
          "\"script_called_directly\":false,\"story_written\":false,\"goal\":["<<goal[0]<<','<<goal[1]<<','<<goal[2]<<"]}";
    if(!report)throw std::runtime_error("status source crossing provenance write failed");
    positions.SetPosition(actor,{center[0]+6.f*nx,center[1],center[2]+6.f*nz});
    return goal;
}
inline StatusStorySource PrepareNativeStatusStoryContact(const std::filesystem::path& root,
    std::string_view world,std::string_view area,unsigned actor,NativeScriptPlayerPositionRuntime& positions,
    NativeMonsterManagerOwner& monsters) {
    if(world!="M09"||!actor||!GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_STATUS_STORY",nullptr,0))
        throw std::runtime_error("status source contact requires explicit M09 fixture");
    NativeMonsterInfoReader info;
    if(!info.Load(root,std::string(world),std::string(area)))throw std::runtime_error(info.LastError());
    const auto position=[](unsigned p){return std::array{
        std::bit_cast<float>(*reinterpret_cast<const unsigned*>(p+172u)),
        std::bit_cast<float>(*reinterpret_cast<const unsigned*>(p+176u)),
        std::bit_cast<float>(*reinterpret_cast<const unsigned*>(p+180u))};};
    const auto player=position(actor);float distance=std::numeric_limits<float>::infinity();
    StatusStorySource selected;std::array<float,3> contact{};unsigned selected_actor{};
    for(const auto& record:info.Records()){
        const auto* attribute=record.buffer_cache.Root().FindAttribute("AAB_MST_ESSBEH_script_func");
        const auto* function=attribute?std::get_if<std::string>(&attribute->value):nullptr;
        if(!function)continue;const unsigned mode=*function=="func7001"?2u:*function=="func7002"?3u:*function=="func7003"?1u:0u;
        if(!mode)continue;
        const auto object=monsters.FindObject(record.name);
        if(!object||!monsters.OwnedComponent(object).ActorBound()||!*reinterpret_cast<const unsigned*>(object+0x184u))continue;
        const auto p=position(object);const auto dx=p[0]-player[0],dy=p[1]-player[1],dz=p[2]-player[2];
        const auto squared=dx*dx+dy*dy+dz*dz;
        if(squared<distance){distance=squared;selected={*function,record.name,mode};contact=p;selected_actor=object;}
    }
    if(!selected_actor)throw std::runtime_error("source status monster is not active in the actual restored scene");
    std::ofstream report(root/"runtime/status-source-contact.json");
    report<<std::setprecision(9)<<"{\"world\":"<<std::quoted(std::string(world))<<",\"area\":"<<std::quoted(std::string(area))
          <<",\"monster\":"<<std::quoted(selected.name)<<",\"source_function\":"<<std::quoted(selected.function)<<",\"expected_mode\":"<<selected.mode
          <<",\"monster_actor\":"<<selected_actor<<",\"contact\":["<<contact[0]<<','<<contact[1]<<','<<contact[2]
          <<"],\"bounded_contact_positioning\":true,\"script_called_directly\":false,\"visibility_or_story_written\":false}";
    if(!report)throw std::runtime_error("status contact provenance write failed");
    // Only the real player position changes. Ordinary world/collision updates
    // must choose and queue the original monster script and execute its SDK.
    positions.SetPosition(actor,{contact[0],contact[1],contact[2]});
    return selected;
}
}
