#pragma once

#include "gpu_test_readback.h"
#include "core/characters/actor_dff_source.h"
#include "core/combat/combat_weapon_hef.h"
#include "core/effects/effect_particle.h"
#include "core/effects/effect_range_random.h"
#include "core/effects/particle_draw.h"
#include "core/effects/render_backend.h"
#include "core/resources/binary_xml_config.h"
#include "core/scene/arena_source.h"
#include "core/objects/game_camera.h"
#include "core/session/gameplay_crt_random.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::test {
struct HefStep {
    std::uint32_t elapsed{},clock{},reference_crt{},reference_range{},target{};
    float delta{};
    portable::RenderCamera camera;
    portable::Matrix emitter{};
    portable::CombatWeaponHef::Pair primary{},secondary{};
};

inline const BinaryXmlNode* HefConfiguration(const BinaryXmlNode& node) {
    if(node.FindAttribute("Hook_Tag")||node.FindAttribute("Attr_Prt_Texture"))return &node;
    for(const auto& child:node.children)if(const auto* found=HefConfiguration(child))return found;
    return nullptr;
}

inline void CaptureHef(vulkan::Host& host,portable::RenderBackend& backend,
                       vulkan::GpuTestReadback& readback,portable::ArenaSource& source,
                       const portable::EffectMemberReader& read,
                       const std::filesystem::path& original_folder,
                       const std::filesystem::path& output_folder,
                       std::string_view id,std::ostream& capture_log) {
    using namespace portable;
    namespace fs=std::filesystem;
    const auto check=[](bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);};
    const std::string name(id);
    check(!name.empty()&&name!="."&&name!=".."&&name.find_first_of("/\\:\t\r\n")==name.npos,"invalid HEF identifier");
    std::ifstream model_file(original_folder/"model.txt");std::string model;
    check(bool(model_file>>model)&&model.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==model.npos,"invalid weapon model");
    std::ifstream replay(original_folder/"replay.tsv"),hooks(original_folder/"hooks.tsv"),poses(original_folder/"pose.tsv");
    std::uint32_t epoch{},seed{},range{};check(bool(replay>>epoch>>seed>>range),"missing HEF replay header");
    std::vector<HefStep> steps;std::uint32_t previous{};
    while((replay>>std::ws).peek()!=EOF){
        HefStep s;std::uint32_t pose_ms{};
        s.camera=GameCameraSystem{}.RenderPose(4.f/3.f);
        check(bool(replay>>s.elapsed>>s.clock>>s.reference_crt>>s.reference_range>>s.target),"invalid HEF replay row");
        check(s.elapsed-previous==17 && (!s.target || s.target==s.elapsed),"invalid HEF replay step");
        s.delta=float(s.elapsed-previous)*0.001f;previous=s.elapsed;
        for(float& v:s.emitter)check(bool(hooks>>v)&&std::isfinite(v),"invalid HEF hook matrix");
        for(auto& p:s.primary)for(float& v:p)check(bool(hooks>>v)&&std::isfinite(v),"invalid HEF blade position");
        for(auto& p:s.secondary)for(float& v:p)check(bool(hooks>>v)&&std::isfinite(v),"invalid HEF secondary blade position");
        check(bool(poses>>pose_ms)&&pose_ms==s.elapsed,"HEF camera timestamp mismatch");
        for(auto* axis:{&s.camera.right,&s.camera.up,&s.camera.at,&s.camera.eye})for(float& v:*axis)check(bool(poses>>v)&&std::isfinite(v),"invalid HEF camera pose");
        steps.push_back(s);
    }
    check(!steps.empty() && replay.eof(),"incomplete HEF replay");
    check((hooks>>std::ws).eof() && (poses>>std::ws).eof(),"extra HEF hook or camera rows");
    auto bytes=read("script\\"+name+".hef");check(bool(bytes),"original HEF missing: "+name);
    BinaryXmlConfig xml;check(xml.Parse(*bytes),"invalid HEF document");const auto* config=HefConfiguration(xml.Root());check(config!=nullptr,"HEF configuration missing");
    const auto* tag=config->FindAttribute("Hook_Tag");const auto kind=tag?tag->ToInt(0):0u;
    auto actor=source.ReadOriginalActorResource("gamedata\\PALWeapon\\"+model+"\\",model,{},true);
    EffectTextures textures(read);ParticleCounts counts;std::uint32_t elapsed{};
    GameplayCrtRandom random([&]{return epoch+elapsed/1000;});random.Seed(seed);
    // Neither HEF host takes the effect-range service. Keep its real initial
    // stream untouched; an external draw on the original will fail alignment.
    EffectRangeRandom ranges(range,[&]{return range;});
    std::unique_ptr<CombatWeaponHef> strip;std::unique_ptr<EffectParticle> particle;Scene particle_mesh;
    const bool secondary=std::any_of(steps.begin(),steps.end(),[](const HefStep& s){
        for(const auto& p:s.secondary)for(float v:p)if(v!=0.f)return true;
        return false;
    });
    if(kind==1u){
        strip=std::make_unique<CombatWeaponHef>(*config,textures,secondary);
    }else if(kind==0u){
        const auto atomic=FindActorHookAtomic(actor,"hook_effect");
        check(bool(atomic)&&actor.render_bindings&&actor.bind_vertices&&actor.dff_source,"HEF weapon emitter geometry missing");
        const auto geometry=actor.render_bindings->atomics.at(*atomic).geometry;
        check(geometry<actor.dff_source->geometry_skinned.size()&&!actor.dff_source->geometry_skinned[geometry],"HEF weapon emitter is skinned or invalid");
        particle=std::make_unique<EffectParticle>(*config,textures,random,counts,actor.bind_vertices->at(geometry),steps.front().emitter);
        particle_mesh=CreateParticleDrawMesh(*particle);
    }else throw std::runtime_error("unsupported HEF Hook_Tag");
    auto renderer=backend.createEffect();check(bool(renderer),"HEF renderer unavailable");
    renderer->Build(strip?strip->Mesh().textures:particle_mesh.textures);
    const auto folder=output_folder/fs::u8path(name);fs::create_directories(folder);
    std::ofstream rng(folder/"rng.tsv");check(bool(rng),"cannot create HEF rng trace");
    rng.exceptions(std::ios::failbit|std::ios::badbit);
    rng<<"ms\tcrt\trange\tcrt_draws\trange_draws\tseeds\tseed\ttarget\n";
    constexpr Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    auto& device=backend.device();std::string error;
    for(const auto& step:steps){
        elapsed=step.elapsed;check(device.setCamera(step.camera,error),error);
        if(particle){particle->SetParentTransform(step.emitter);particle->SetSceneCamera(step.camera);particle->Advance(step.delta);}
        else strip->Advance(step.delta,step.primary,secondary?std::optional(step.secondary):std::nullopt);
        const auto snap=random.Snapshot();rng<<elapsed<<'\t'<<snap.state<<'\t'<<ranges.State()<<'\t'<<snap.draws<<'\t'<<ranges.Draws()<<'\t'<<snap.seeds<<'\t'<<snap.seed<<'\t'<<step.target<<'\n';
        if(!step.target)continue;
        check(device.beginFrame({0,0,0,255},error),error);std::uint32_t triangles{};
        try{
            if(particle)triangles=DrawAttachedParticles(*renderer,particle_mesh,*particle,step.camera);
            else{
                const auto mesh=strip->Mesh();
                if(!mesh.draws.empty())triangles=renderer->Render(mesh.vertices,mesh.draws,identity,strip->RenderState());
            }
        }
        catch(...){if(device.endFrame(error))device.discardCompletedFrame(error);host.WaitIdle();throw;}
        check(device.endFrame(error),error);readback.Record();check(device.present(error),error);host.WaitIdle();auto rgb=readback.ReadRgb();
        const auto extent=host.extent();std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> surface(SDL_CreateRGBSurfaceWithFormatFrom(rgb.data(),int(extent.width),int(extent.height),24,int(extent.width)*3,SDL_PIXELFORMAT_RGB24),SDL_FreeSurface);
        check(bool(surface),SDL_GetError());const auto path=(folder/(std::to_string(step.target)+".bmp")).u8string();check(SDL_SaveBMP(surface.get(),reinterpret_cast<const char*>(path.c_str()))==0,SDL_GetError());
        const bool visible=std::any_of(rgb.begin(),rgb.end(),[](auto v){return v!=0;});
        capture_log<<name<<'\t'<<step.target<<'\t'<<(visible?"visible":"blank")<<'\t'<<triangles<<"\t0\t0\t0\t\n";
    }
}
}
