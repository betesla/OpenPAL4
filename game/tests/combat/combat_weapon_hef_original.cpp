#include "core/combat/combat_weapon_hef.h"
#include "core/characters/actor_dff_source.h"
#include "core/effects/effect_particle.h"
#include "core/effects/particle_draw.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include "core/scene/arena_source.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <tuple>
using namespace pal4::portable;
namespace {
void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
const pal4::BinaryXmlNode* Find(const pal4::BinaryXmlNode& n){if(n.FindAttribute("Hook_Tag"))return &n;for(const auto& c:n.children)if(auto* p=Find(c))return p;return nullptr;}
const pal4::BinaryXmlNode* ParticleConfig(const pal4::BinaryXmlNode& node){
    if(node.FindAttribute("Attr_Prt_Texture"))return &node;
    for(const auto& child:node.children)if(const auto* config=ParticleConfig(child))return config;
    return nullptr;
}
class FixtureRandom final:public ParticleRandom {
public:
    unsigned Time() override{return 971u;}
    void Seed(unsigned seed) override{state=seed;}
    int Next15() override{state=state*214013u+2531011u;return (state>>16u)&32767u;}
private:
    unsigned state{1};
};
void ParticleHef(ArenaSource& source,const char* model,const std::vector<std::uint8_t>& bytes,
                 std::size_t vertex_count,EffectTextures& textures){
    pal4::BinaryXmlConfig xml;
    Check(xml.Parse(bytes),"invalid original particle HEF");
    const auto* config=ParticleConfig(xml.Root());
    Check(config && !config->FindAttribute("Hook_Tag"),"fixture must use implicit native HookEffect profile");
    const auto actor=source.ReadOriginalActorResource("gamedata\\PALWeapon\\"+std::string(model)+"\\",model,{},true);
    const auto emitter=FindActorHookAtomic(actor,"hook_effect");
    Check(emitter && actor.bind_vertices && actor.render_bindings && actor.dff_source,
          "original HookEffect geometry missing");
    const auto geometry=actor.render_bindings->atomics.at(*emitter).geometry;
    Check(geometry<actor.dff_source->geometry_skinned.size(),"original HookEffect skin metadata missing");
    Check(!actor.dff_source->geometry_skinned[geometry],"original HookEffect emitter is skinned");
    Check(!actor.palettes.empty(),"fixture must preserve the independent rigid draw palette");
    const auto& vertices=actor.bind_vertices->at(geometry);
    Check(vertices.size()==vertex_count,"original HookEffect emitter vertex count differs");
    FixtureRandom base_random,translated_random;
    ParticleCounts counts;
    Matrix base{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    auto translated=base;translated[12]=500;
    EffectParticle base_particles(*config,textures,base_random,counts,vertices,base);
    EffectParticle translated_particles(*config,textures,translated_random,counts,vertices,translated);
    for(unsigned frame=0;frame<12;++frame){base_particles.Advance(.01);translated_particles.Advance(.01);}
    const auto* billboards=config->FindAttribute("Attr_Prt_Is_Billboard");
    Check(base_particles.IsCollection()==bool(billboards && billboards->ToInt(0)),"wrong HEF particle type");
    if(base_particles.IsCollection()){
        auto mesh=CreateParticleDrawMesh(base_particles);
        Check(!mesh.draws.empty() && !mesh.textures.empty(),"missing HEF billboard resource");
        unsigned draws=0;
        PrepareParticleDraws(mesh,base_particles,ParticleCameraAxes(RenderCamera{}),{},
            [&](const auto& matrix,const auto& state,auto appearance){
                ValidateEffectMatrix(matrix);
                Check(appearance.size()==1 && state.blend,"missing HEF collection material");
                ++draws;
            });
        Check(draws>1 && draws<=base_particles.CollectionVisuals().size(),"HEF billboard draws missing");
        return;
    }
    const auto samples=base_particles.Snapshot(), shifted=translated_particles.Snapshot();
    Check(samples.size()>1 && samples.size()==shifted.size(),"original HookEffect did not emit matching particles");
    bool spans_geometry=false;
    for(std::size_t i=0;i<samples.size();++i){
        Check(std::abs(shifted[i].position[0]-samples[i].position[0]-500)<.01f,
              "original HookEffect does not use the emitter LTM");
        spans_geometry|=std::abs(samples[i].position[0]-samples.front().position[0])>1.f;
    }
    Check(spans_geometry,"original HookEffect collapsed to an anchor");
    auto mesh=CreateParticleScene(base_particles);
    RenderCamera camera;
    camera.right={0,0,-1};camera.up={0,1,0};camera.at={1,0,0};
    UpdateParticleScene(mesh,base_particles,ParticleCameraAxes(camera));
    // The U edge projects to screen-right even for a rotated sprite and camera.
    const auto& left=mesh.vertices[0];
    const auto& right=mesh.vertices[1];
    const auto& first=samples.front();
    Check(std::abs((right.position[2]-left.position[2])-first.size[0]*std::cos(first.rotation))<.001f &&
          std::abs((right.position[1]-left.position[1])+first.size[0]*std::sin(first.rotation))<.001f &&
          left.uv0[0]<right.uv0[0],"weapon particle U axis or rotation is mirrored");
    Check(mesh.draws.front().count==samples.size()*6,"original HookEffect mesh missing");
}
}
int main(int argc,char** argv)try{
 Check(argc==2,"expected original gamedata directory");
 std::ifstream f(ResolveOriginalPath(std::filesystem::path(argv[1])/"effect.cpk"),std::ios::binary);Check(bool(f),"effect archive missing");PackageReader package(f);
 const auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);};
 auto bytes=read("script\\DG-04.hef");Check(bool(bytes),"DG-04 HEF missing");pal4::BinaryXmlConfig xml;Check(xml.Parse(*bytes),"DG-04 HEF parse failed");auto* config=Find(xml.Root());Check(config,"DG-04 hook configuration missing");
 EffectTextures textures(read);CombatWeaponHef hef(*bytes,textures,false);
 CombatWeaponHef::Pair pair{{{0,0,0},{0,10,0}}};hef.Advance(.01,pair);Check(hef.Mesh().vertices.empty(),"single sample rendered a strip");
 pair[0][0]=5;pair[1][0]=5;hef.Advance(.01,pair);auto mesh=hef.Mesh();Check(mesh.vertices.size()==6 && mesh.draws.size()==1 && !mesh.textures.empty(),"DG-04 moving hooks did not render");
 Check(hef.RenderState().destination==EffectBlendFactor::one,"DG-04 blend differs");hef.Advance(1.0,pair);Check(hef.Mesh().vertices.empty(),"DG-04 old samples did not expire");hef.Close();Check(!hef.Active()&&hef.Mesh().vertices.empty()&&textures.Size()==0,"DG-04 context retirement failed");
 ArenaSource source(argv[1]);
 for(const auto& fixture:{std::tuple{"WL18","ZLS-27_1",89u},std::tuple{"WT25","ZL-30",77u},
                         std::tuple{"WT25","ZL-30_1",77u},std::tuple{"WL18","ZLS-17",89u}}){
     const auto& [model,name,count]=fixture;
     const auto particle=read("script\\"+std::string(name)+".hef");
     Check(bool(particle),"original enchantment HEF missing");
     ParticleHef(source,model,*particle,count,textures);
     Check(textures.Size()==0,"original HookEffect texture lifetime did not balance");
 }
 std::cout<<"DG-04 strip and original WL18/WT25 mesh-emitter HEF contracts passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
