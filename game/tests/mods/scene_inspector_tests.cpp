#include "render/vulkan/scene_inspector_internal.h"
#include "render/vulkan/atomic_mesh.h"
#include "core/scene/bsp_world_source.h"
#include "core/scene/scene_dff_source.h"
#include <cmath>
#include <iostream>

namespace {
using namespace pal4::portable;
using namespace pal4::vulkan;
void Require(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
}
inspection::Sources House(){
    Scene scene;
    scene.vertices.resize(6);
    scene.vertices[1].position[1]=42;
    scene.draws={{0,3,0,-1,{}},{3,3,0,-1,{}}};
    scene.textures.resize(1);
    auto world=std::make_shared<BspWorldSource>();
    world->texture_names={"door"};
    for(int i=0;i<2;++i){
        auto& sector=world->sectors.emplace_back();
        sector.firstDraw=i;sector.drawCount=1;sector.materialWindowBase=10;
        sector.triangles.push_back({{0,1,2},3});
    }
    scene.bsp_source=world;
    return inspection::Describe(scene);
}
inspection::Sources Layer(){
    Scene scene;
    scene.vertices.resize(3);
    scene.draws={{0,3,0,-1,{}}};
    scene.textures.resize(1);
    auto layer=std::make_shared<SceneDffSource>();
    layer->textures.push_back({"door",0,{}});
    layer->original_member="GameData/PALWorld/Q01/Q01/Q01_clip.dff";
    layer->draws.push_back({14,3});
    scene.dff_source=layer;
    return inspection::Describe(scene);
}
std::array<std::uint8_t,3> Submit(const inspection::Sources& materials,unsigned index,float eye=0){
    inspection::Bind bind(materials,index);
    Require(inspection::Bound(),"unbound slot");
    RenderCamera camera;camera.eye[0]=eye;
    std::array<float,4> color{1,1,1,.75f};
    const auto marker=inspection::Capture(AtomicBatch{},{},{},camera,{},320,240,false,color);
    std::array<std::uint8_t,3> rgb{};
    if(marker)for(unsigned i=0;i<3;++i)rgb[i]=std::uint8_t(std::lround((*marker)[i]*255.f));
    return rgb;
}
void Check(){
    Require(!SceneInspectionEnabled() && House().empty(),"disabled mode retained geometry");
    EnableSceneInspection(true);
    const auto house=House();
    const auto layer=Layer();
    SetScenePickPass(true);
    SceneViewScope view("Q01/Q01","main");
    const auto rgb=Submit(house,0);
    Submit(house,1);
    Submit(layer,0);
    const auto first=view.Publish();
    const auto* hit=PickScenePixel(*first,rgb[0],rgb[1],rgb[2]);
    Require(hit && hit->slot=="gamedata/palworld/q01/q01/q01.bsp#sector/0/material/13","wrong source window");
    Require(first->materials[2].slot=="gamedata/palworld/q01/q01/q01_clip.dff#atomic/14/material/3","wrong DFF slot");
    Require(!PickScenePixel(*first,rgb[0],rgb[1],rgb[2]^4),"damaged marker accepted");
    Require(StageScenePatch("a",hit->slot,{1,0,0}) && !StageScenePatch("b",hit->slot,{0,1,0}),"conflict lost");
    SetScenePickPass(false);
    SetSceneShaderSource("mod://a/shader");
    SceneViewScope second("q01/q01","main");
    Submit(house,1);
    {
        SceneViewScope mirror("q01/q01","mirror");
        Submit(house,0,17);
        bool refused=false;
        try{SceneViewScope loop("q01/q01","mirror-2");}catch(const std::logic_error&){refused=true;}
        Require(refused && !UndoScenePatch("a"),"unbounded or mutable subview");
        const auto child=mirror.Publish();
        Require(child->depth==1 && child->camera->eye[0]==17 && LastSceneSnapshot()==first,"view mixed");
    }
    Submit(house,0);
    Submit(layer,0);
    const auto patched=second.Publish();
    Require(!patched->pick && patched->materials[1].slot==hit->slot && patched->materials[1].owner=="a" &&
            patched->materials[1].color==std::array<float,4>{1,0,0,.75f} && patched->materials[1].shader=="mod://a/shader",
            "lost staged patch or changed alpha");
    Require(patched->materials[0].color[1]==1 && patched->materials[2].color[1]==1,"shared texture contaminated");
    Require(!UndoScenePatch("b") && UndoScenePatch("a"),"owner mismatch");
    SceneViewScope again("q01/q01","main");
    Submit(House(),0,33);
    auto restored=again.Publish();
    Require(restored->materials[0].color[1]==1 && restored->camera->eye[0]==33,"bad rebuild or undo");
    EnableSceneInspection(false);
    Require(!LastSceneSnapshot() && hit->geometry->maximum[1]==42 && hit->owner.empty(),"borrowed snapshot");
}
}
int main(){
    try{Check();std::cout<<"scene-inspector: ok\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
