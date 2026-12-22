#include "gpu_test_readback.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "../../render/vulkan/skin_palette.h"
#include "../../render/vulkan/skin_cutout_group.h"
#include "../../render/vulkan/skin_draw_run.h"
#include "core/characters/actor_playback.h"
#include "core/base/frame_worker.h"
#include "core/characters/actor_runtime_state.h"
#include <bit>
#include "core/characters/actor_dff_source.h"
#include "core/scene/arena_source.h"
#include "core/effects/scene_render_queue.h"
#include "core/scene/scene_npcs.h"
#include "core/scene/scene_object_resource.h"
#include "core/characters/npc_blend.h"
#include "core/scene/arena.h"
#include "core/effects/effect_playback.h"
#include "core/resources/package.h"
#include "core/resources/game_path.h"
#include "core/characters/actor_root_events.h"
#include <fstream>
#include <random>
#include <cmath>
#include <rw.h>

#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
void Check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}


// Original PALObject archive: these 17 rigid models contain 48 geometries
// with opaque zero RGB prelight. OJ36 is the unaffected painting on OJ37.
void CheckObjectAmbient(RenderBackend& backend,ArenaSource& assets) {
    auto& device=backend.device();
    std::string error;
    auto target=backend.createRenderTexture({192,192,RenderTextureFormat::rgba8},error);
    Check(bool(target),error);
    const auto previous=device.ambientLight();
    for(const std::string name:{"OJ37","OJ36","CS41","CSAF","CSQ","DF21","DFD","DGR","H_065",
                                "JQR","JQV","OJ31","OJ32","PN","SWD","XM12","XM13","ZZA"}){
        auto actor=assets.ReadOriginalActorResource("gamedata\\PALObject\\"+name+"\\",name,{},true);
        Check(actor.dff_source && actor.dff_source->scene_object,name+" object provenance lost");
        PrepareActorInstanceRoot(actor);
        auto renderer=backend.createActor();
        renderer->Build(actor);
        const auto sphere=ActorBindSphere(actor);
        Check(sphere && (*sphere)[3]>0,name+" invalid bounds");
        const float r=(*sphere)[3];
        auto draw=[&](float intensity){
            Check(device.setAmbientLight({intensity,intensity,intensity,1.f},error),error);
            Check(device.setRenderTarget(target.get(),error),error);
            Check(device.beginFrame({0,0,0,255},error),error);
            SceneRenderQueue queue;
            ActorRenderOptions options;
            options.alpha_queue=&queue;
            renderer->Render({},options);
            queue.Flush();
            Check(device.endFrame(error) && device.present(error) && device.setRenderTarget(nullptr,error),error);
            return target->CapturePixels().rgba;
        };
        unsigned lit{},changed{};
        // Thin signs and scrolls can be back-facing or edge-on.
        for(int axis:{2,0,1}){
            for(float sign:{1.f,-1.f}){
                RenderCamera c;
                c.projection=RenderProjection::parallel;
                c.viewWindow={r*1.1f,r*1.1f};c.farPlane=r*8;
                c.eye={(*sphere)[0],(*sphere)[1],(*sphere)[2]};
                c.eye[axis]-=sign*r*3;
                c.at={};c.at[axis]=sign;
                c.right={};c.right[(axis+1)%3]=sign;
                c.up={};c.up[(axis+2)%3]=1;
                Check(device.setCamera(c,error),error);
                const auto dark=draw(0.f),light=draw(1.f);
                for(std::size_t i=0;i<light.size();i+=4){
                    if(light[i]+light[i+1]+light[i+2]>30)++lit;
                    if(light[i]+light[i+1]+light[i+2]>dark[i]+dark[i+1]+dark[i+2]+30)++changed;
                }
            }
            if(lit && (changed || name=="OJ36"))break;
        }
        Check(lit && (name=="OJ36" ? !changed : changed>0),name+" object ambient readback mismatch");
    }
    Check(previous ? device.setAmbientLight(*previous,error) : device.clearAmbientLight(error),error);
    std::cout<<"17 original PALObject ambient readbacks and OJ36 unaffected control passed\n";
}

void CheckLargePalette(RenderBackend& backend) {
    constexpr Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    constexpr unsigned bones=256;
    Actor fixture;
    fixture.frames.resize(bones,{-1,identity});
    const auto vertex=[&](unsigned bone,float x,float y) {
        fixture.mesh.vertices.push_back({{x,y,3},{0,0},{0,0},{1,1,1,1}});
        fixture.influences.push_back({{bone,0,0,0},{1,0,0,0}});
    };
    for(unsigned i=0;i<bones;++i)fixture.palettes.push_back({i,identity});
    for(unsigned i=0;i<255;++i)vertex(i,10.f,0.f);
    vertex(253,-.85f,-.3f);
    vertex(254,-.55f,.32f);
    vertex(255,-.25f,-.3f);
    fixture.mesh.draws.push_back({0,258,-1,-1,{1,0,0,1}});
    auto& bindings=fixture.render_bindings.emplace();
    bindings.materials={{255,0,0,255}};
    bindings.geometry_materials={{0}};
    bindings.geometry_flags={rw::Geometry::POSITIONS|rw::Geometry::MODULATE};
    bindings.atomics={{0,0}};
    bindings.draws={{0,0}};
    bindings.material_surface_properties=std::vector<std::array<float,3>>{{1,0,1}};

    auto actor=backend.createActor();
    actor->Build(fixture);
    Check(actor->stats().max_batch_bones==bones && actor->stats().atomics==1,
          "Vulkan actor bridge split or truncated the 256-bone draw");
    auto& device=backend.device();
    std::string error;
    auto image=backend.createRenderTexture({120,80,RenderTextureFormat::rgba8},error);
    Check(bool(image),error);
    RenderCamera camera;
    camera.projection=RenderProjection::parallel;
    camera.viewWindow={1,1};
    camera.farPlane=10;
    Check(device.setCamera(camera,error),error);
    const auto render=[&] {
        Check(device.setRenderTarget(image.get(),error),error);
        Check(device.beginFrame({0,0,0,255},error),error);
        DrawSkinRun([&]{ actor->Render({},{}); });
        Check(device.endFrame(error),error);
        Check(device.present(error),error);
        Check(device.setRenderTarget(nullptr,error),error);
        return image->CapturePixels().rgba;
    };
    const auto at=[](const auto& pixels,unsigned x){return pixels[(40u*120+x)*4];};
    SetVulkanAtomicProfiling(backend,true);
    const auto before=render();
    Check(VulkanAtomicMetrics(backend).gpuSkinVertices>=258,"high-index triangle missed GPU skinning");
    SetVulkanAtomicProfiling(backend,false);
    // RenderWare's camera-right maps to screen-left. With the unit parallel
    // camera, world x=-0.55 projects to pixel 93 of this 120-pixel target.
    Check(at(before,93)>240 && at(before,27)==0,
          "bind-pose high-index triangle is absent or misplaced: left="+std::to_string(at(before,27))+" right="+std::to_string(at(before,93)));
    std::vector<Matrix> moved(bones,identity);
    for(unsigned i=253;i<bones;++i)moved[i][12]=1.1f;
    actor->SetFrames(moved);
    const auto after=render();
    // Bones 253..255 translate by +1.1: the center moves to x=+0.55,
    // which projects to pixel 27. The old location must become clear.
    Check(at(after,27)>240 && at(after,93)==0,
          "bones above index 64 did not move their triangle on the GPU: left="+std::to_string(at(after,27))+" right="+std::to_string(at(after,93)));
    std::cout<<"Vulkan actor readback passed for 256 bones and vertex influences 253 through 255\n";
}

// Exercise the actual original actor materials through SceneNpcs and the
// shared blend handler; the isolated world-membership adapter is observable.
void CheckNpcBlendOriginal(RenderBackend& backend,const Actor& original) {
    struct Resource final:SceneObjectResource {
        std::shared_ptr<ActorRenderer> actor;Matrix model{};bool entered{};
        explicit Resource(std::shared_ptr<ActorRenderer> value):actor(std::move(value)){}
        ActorPoseConsumer AnimationConsumer()override{throw std::logic_error("unexpected NPC animation");}
        void InitializeActorResource(std::span<std::uint32_t>)override{}
        void SetActorPosition(Point3)override{}
        void SetActorRotation(Point3)override{}
        void SetMaterialColor(std::uint32_t value)override{actor->SetMaterialColor(value);actor->RefreshAlphaBindings();}
        void SetRoot(Point3,Point3,float,bool)override{}
        const Matrix& Model()const override{return model;}
        void EnterWorld()override{entered=true;}
        void LeaveWorld()override{entered=false;}
        SceneWorldActorHandle WorldHandle()const override{return {entered?1u:0u};}
        void SetFrustumCallbacks(bool)override{}
    };
    ArenaResources arena;SceneNpc npc;npc.name="original101";npc.resource="101";npc.flags[0]=1;arena.catalog.npcs.push_back(npc);
    ArenaActor source;source.name=npc.name;source.actor=original;source.actor.clips.clear();arena.actors.push_back(std::move(source));
    auto renderer=std::shared_ptr<ActorRenderer>(backend.createActor());renderer->Build(arena.actors[0].actor);
    auto resource=std::make_shared<Resource>(renderer);
    SceneNpcs npcs(arena,[](auto)->std::optional<std::vector<std::uint8_t>>{return {};},{},[&](auto,const auto&,const auto&){return resource;},0);
    NpcBlends blend(npcs);const ScriptToken token{77,1};
    auto& device=backend.device();std::string error;
    auto image=backend.createRenderTexture({320,240,RenderTextureFormat::rgba8},error);Check(bool(image),error);
    const auto bounds=ActorBindSphere(original);Check(bounds&&(*bounds)[3]>0,"original NPC model bounds");
    const auto radius=(*bounds)[3];RenderCamera camera;camera.projection=RenderProjection::parallel;
    camera.eye={(*bounds)[0],(*bounds)[1],(*bounds)[2]-3*radius};camera.viewWindow={radius*1.5f,radius*1.125f};camera.farPlane=radius*8;
    Check(device.setCamera(camera,error),error);
    const auto render=[&]{Check(device.setRenderTarget(image.get(),error),error);Check(device.beginFrame({0,0,0,255},error),error);
        SceneRenderQueue queue;ActorRenderOptions options;options.alpha_queue=&queue;if(resource->entered)renderer->Render({},options);queue.Flush();
        Check(device.endFrame(error)&&device.present(error)&&device.setRenderTarget(nullptr,error),error);return image->CapturePixels().rgba;};
    const auto opaque=render();Check(blend.Start(token,npc.name,1,true).suspend,"original NPC blend did not wait");
    Check(blend.Advance(.5f).empty(),"original NPC blend completed early");const auto half=render();
    const auto completed=blend.Advance(.5f);Check(completed.size()==1&&completed[0].token==token&&!resource->entered,"original NPC blend did not leave");
    const auto hidden=render();Check(opaque!=half&&half!=hidden&&opaque!=hidden,"original NPC blend GPU output did not change");
    std::cout<<"original 101 NPC blend opaque, half and leave GPU readback passed\n";
}

void CheckOriginal495MissingTexture(RenderBackend& backend,ArenaSource& source){
    auto actor=source.ReadOriginalActorResource("gamedata\\PALActor\\495\\","495",{},true);
    Check(bool(actor.dff_source),"495 original DFF metadata missing");
    const auto& bindings=actor.dff_source->textures;
    const auto missing=std::find_if(bindings.begin(),bindings.end(),[](const auto& value){return value.name=="Map #36";});
    Check(missing!=bindings.end() && missing->texture==ActorDffTexture::MissingTexture,
          "495 original missing Map #36 was not preserved");
    Check(std::any_of(bindings.begin(),bindings.end(),[&](const auto& value){return value.texture<actor.mesh.textures.size();}),
          "495 original present textures were lost");
    const auto& draw_bindings=*actor.render_bindings;
    std::uint32_t untextured_triangles{};
    for(std::size_t i=0;i<draw_bindings.draws.size();++i){
        const auto& binding=draw_bindings.draws[i];
        if(draw_bindings.atomics.at(binding.atomic).geometry!=3 || binding.material_slot!=1)continue;
        const auto& draw=actor.mesh.draws.at(i);
        Check(draw.diffuse==-1,"495 missing material unexpectedly has a diffuse texture");
        untextured_triangles+=draw.count/3;
    }
    Check(untextured_triangles==16,"495 missing material did not retain its 16 original triangles");
    PrepareActorInstanceRoot(actor);
    auto renderer=backend.createActor();renderer->Build(actor);
    Check(renderer->stats().native_dff && renderer->stats().triangles>=untextured_triangles,
          "495 native stream did not retain the missing-texture geometry");
    auto& device=backend.device();std::string error;
    Check(device.beginFrame({0,0,0,255},error),error);
    SceneRenderQueue queue;ActorRenderOptions options;options.alpha_queue=&queue;
    renderer->Render({},options);queue.Flush();
    Check(device.endFrame(error)&&device.present(error),error);
    auto corrupt=actor;
    auto metadata=std::make_shared<ActorDffSource>(*actor.dff_source);
    const auto broken=std::find_if(metadata->textures.begin(),metadata->textures.end(),[](const auto& value){return value.name=="Map #36";});
    broken->texture=static_cast<std::uint32_t>(actor.mesh.textures.size());
    corrupt.dff_source=std::move(metadata);
    bool rejected=false;
    try{auto invalid=backend.createActor();invalid->Build(corrupt);}
    catch(const std::exception& error){rejected=std::string_view(error.what()).find("texture binding index out of range")!=std::string_view::npos;}
    Check(rejected,"495 corrupt texture metadata was accepted as a missing texture");
}

void CheckOriginalHandEffect(RenderBackend& backend,ArenaSource& source,const std::filesystem::path& data){
    struct Random final:ParticleRandom{std::mt19937 random;unsigned Time()override{return 1234;}void Seed(unsigned n)override{random.seed(n);}int Next15()override{return int(random()&32767);}} random;
    std::ifstream file(ResolveOriginalPath(data/"effect.cpk"),std::ios::binary);Check(bool(file),"original effect archive missing");PackageReader package(file);
    const EffectMemberReader read=[&](auto name)->std::optional<std::vector<std::uint8_t>>{return package.ReadIfPresent(name);};
    EffectDocuments documents(read);EffectTextures textures(read);ParticleCounts particles;EffectObjectCounts objects;
    EffectPlayback effects([&](auto name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects);
    RenderCamera camera;camera.eye={0,50,-250};camera.farPlane=10000;effects.SetSceneCamera(camera);
    for(bool left:{false,true}){
        const std::string model=left?"106":"103";const auto base="gamedata\\PALActor\\"+model+"\\";
        auto actor=source.ReadOriginalActorResource(base,model,{},true);PrepareActorInstanceRoot(actor);
        auto renderer=backend.createActor();renderer->Build(actor);auto root=renderer->OriginalRootConsumer();
        ActorPlayback playback(actor,model,[&](std::string_view member){const auto slash=member.find_last_of("/\\");return source.ReadObjectMember("gamedata\\PALActor\\"+std::string(member.substr(0,slash))+"\\",member.substr(slash+1));},{},false,{},renderer->OriginalAnimationConsumer());
        Check(playback.SelectCaseInsensitive("Z01"),"original hand animation missing");
        if(left)Check(!renderer->SceneHandHookMatrix(false),"original 106 unexpectedly has a right-hand weapon hook");
        const auto position=[&]{const auto m=renderer->SceneHandHookMatrix(left);Check(bool(m),"original actor missing expected hand hook: "+model);return Point3{(*m)[12],(*m)[13],(*m)[14]};};
        auto handle=effects.CreateUnpausedAt("H_TL03.2",position(),1,false);Check(effects.Contains(handle),"original H_TL03.2 missing");
        effects.SetPositionFollower(handle,position);Check(effects.BeginWaiting(handle),"original hand effect did not start");
        for(unsigned i=0;i<2;++i){playback.Seek(i?std::min(playback.Duration()*.5f,.5f):0.f);(void)root({ActorRootOperation::update_objects});const auto expected=position();effects.Advance(.01f);const auto* dialog=effects.Dialog(handle);Check(dialog!=nullptr,"hand effect finished early");const auto actual=dialog->WorldTransform();for(unsigned axis=0;axis<3;++axis)Check(std::fabs(actual[12+axis]-expected[axis])<.01f,"hand effect did not follow animated hook");}
        effects.Stop(handle);Check(!effects.Contains(handle),"hand effect did not retire");
    }
    effects.Clear();std::cout<<"original 103 right and 106 left animated H_TL03.2 hooks passed\n";
}
void CheckCutoutCoverage() {
    AtomicMesh mesh;
    mesh.vertices.resize(6);
    for(unsigned i=0;i<6;++i){
        mesh.vertices[i].position={i<3?-.4f:.4f,float(i%3)*.1f,0};
        mesh.vertices[i].color[3]=1;
        mesh.vertices[i].uv={1.25f,-.75f};
        mesh.indices.push_back(i);
    }
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    AtomicBatch a{},b{};
    a.indexCount=b.indexCount=3;b.firstIndex=3;
    SkinCutoutGroup group;
    Check(group.Add(mesh,a,identity,.01f,.01f) && group.Add(mesh,b,identity,.01f,.01f) &&
          !group.Add(mesh,a,identity,.01f,.01f),"cutout range overlap was not preserved");
    auto behind=identity;behind[15]=-1;
    Check(!SkinCutoutGroup{}.Add(mesh,a,behind,.01f,.01f),"behind-camera range accepted");
    Check(AdjacentSkinMaterial(a,b),"adjacent ranges rejected");
    auto different=b;
    different.culling=1;
    Check(!AdjacentSkinMaterial(a,different),"different culling states merged");
    different=b;different.firstIndex++;
    Check(!AdjacentSkinMaterial(a,different),"non-contiguous indices merged");
    auto vertex=mesh.vertices[0];
    vertex.environmentColor={.25f,.25f,.25f,.25f};
    vertex.lightUv={std::bit_cast<float>(1u<<16),std::bit_cast<float>((3u<<16)|2u)};
    SkinRows rows(12);
    for(unsigned i=0;i<4;++i)rows[3*i][3]=float(1u<<i);
    Check(SkinCoveragePosition(vertex,rows)[0]==3.75f,"packed four-way palette mismatch");
    std::array<std::uint8_t,16*16*4> pixels;pixels.fill(255);
    pixels[(12*16+12)*4+3]=0;
    SkinOpaqueTiles tiles;
    tiles.Build(pixels.data(),16,16,16*4);
    Check(tiles.Covers(mesh,a),"solid cloth region was not recognized");
    mesh.vertices[0].uv={1.75f,-.25f};
    Check(!tiles.Covers(mesh,a),"transparent texels lost their fringe");
    mesh.vertices[0].uv={.25f,-.75f};
    Check(!tiles.Covers(mesh,a),"wrap seam lost its fringe");
}
void CheckSortedRuns() {
    SceneRenderQueue queue;
    std::vector<unsigned> draws;
    static unsigned runs;
    runs=0;
    const auto scope=+[](const std::function<void()>& draw){++runs;draw();};
    // A different command moves between the two runs only after depth sort.
    for(unsigned i:{1u,5u,2u,4u,3u})
        queue.Enqueue(float(i),[&,i]{draws.push_back(i);},i==3?nullptr:scope);
    queue.Flush();
    Check(runs==2 && draws==std::vector<unsigned>{5,4,3,2,1},"scene draw ranges crossed an ordering barrier");
}
void CheckAnimation(RenderBackend& backend,Host& host,const Actor& actor,const std::string& model,const std::string& clip) {
    auto& device = backend.device();
    auto renderer = backend.createActor();
    renderer->Build(actor);
    const auto& stats = renderer->stats();
    Check(stats.native_dff && stats.triangles && stats.atomics, "actor did not build from the original DFF");
    renderer->SetFrustumCallbacks(true);
    const auto bounds = ActorBindSphere(actor);
    Check(bounds.has_value() && (*bounds)[3] > 0.f, "actor has no bind sphere");
    const float radius = (*bounds)[3];
    RenderCamera camera;
    camera.projection = RenderProjection::parallel;
    camera.eye = {(*bounds)[0], (*bounds)[1], (*bounds)[2] - radius * 3.f};
    camera.viewWindow = {radius * 1.5f, radius * 1.125f};
    camera.farPlane = radius * 8.f;
    std::string error;
    Check(device.setCamera(camera, error), error);
    GpuTestReadback readback(host);
    readback.Allocate();
    ActorPlayback playback(actor, model, [](auto)->std::optional<std::vector<std::uint8_t>> { return {}; },
                           {}, false, {}, renderer->OriginalAnimationConsumer());
    Check(playback.Select(clip), "original animation unavailable");
    SetVulkanAtomicProfiling(backend,true);
    const auto render = [&](bool drawActor, bool advanceAfterQueue=false, bool observe=false) {
        if (!device.beginFrame({0,0,0,255}, error)) throw std::runtime_error(error);
        if (drawActor) {
            SceneRenderQueue queue;
            ActorRenderOptions options;
            options.alpha_queue = &queue;
            if(observe)options.submission_observer=[](const SceneSubmission&){};
            renderer->Render({}, options);
            if(advanceAfterQueue)playback.Seek(0.f);
            queue.Flush();
        }
        if (!device.endFrame(error)) throw std::runtime_error(error);
        readback.Record();
        if (!device.present(error)) throw std::runtime_error(error);
        host.WaitIdle();
        return readback.ReadRgb();
    };
    const auto clear = render(false);
    Check(std::none_of(clear.begin(), clear.end(), [](auto channel) { return channel != 0; }),
          "clear control unexpectedly contains drawn pixels");
    playback.Seek(0.f);
    const auto first = render(true);
    const auto grouped=VulkanAtomicMetrics(backend);
    Check(render(true,false,true)==first,"batched bind-time pixels differ from per-Atomic draws");
    const auto individual=VulkanAtomicMetrics(backend);
    Check(grouped.gpuSkinVertices>0 && individual.gpuSkinVertices==0,"missing GPU or reference CPU skin path");
    const auto checkSmooth=[&](const auto& expected){
        SetVulkanReducedDetail(backend,true);
        const auto smooth=render(true);
        const auto fast=VulkanAtomicMetrics(backend);
        SetVulkanReducedDetail(backend,false);
        std::size_t changed=0,covered=0;
        for(std::size_t i=0;i<expected.size();i+=3){
            bool diff=false,visible=false;
            for(unsigned c=0;c<3;++c){
                diff|=expected[i+c]!=smooth[i+c];
                visible|=expected[i+c]!=0 || smooth[i+c]!=0;
            }
            changed+=diff;covered+=visible;
        }
        std::cout<<model<<" smooth changed RGB pixels "<<changed<<"/"<<covered
                 <<", indexed draws "<<fast.indexedDraws<<", GPU vertices "<<fast.gpuSkinVertices<<'\n';
        if(model=="308")Check(fast.indexedDraws<individual.indexedDraws && fast.gpuSkinVertices>0,
                              "dancer submesh merging did not reduce actual indexed draws");
        Check(covered && changed*100<=covered,"smooth batching changed more than 1% of actor pixels");
    };
    checkSmooth(first);
    if(model=="308")Check(grouped.bufferUploads<individual.bufferUploads,"dancer did not batch vertex/index uploads");
    std::cout<<model<<" buffer uploads "<<individual.bufferUploads<<" -> "<<grouped.bufferUploads
             <<", indexed draws "<<individual.indexedDraws<<" -> "<<grouped.indexedDraws<<'\n';
    playback.Seek(.25f);
    const auto second = render(true);
    Check(render(true,false,true)==second,"batched moving pixels differ from per-Atomic draws");
    checkSmooth(second);
    Check(first != clear && second != clear, "original actor did not draw in both sampled poses");
    Check(first != second, "original animation did not change the Vulkan output");
    // A sparse update can draw correctly while leaving unused palette rows
    // stale. A checkpoint must still describe the complete, current pose.
    const auto checkpoint=renderer->CaptureRuntimeState();
    std::size_t checkedNodes{};
    for(const auto& node:checkpoint.native.render_nodes){
        if(!node || node->palette.size()<=1)continue;
        ++checkedNodes;
        for(std::size_t i=0;i<node->palette.size();++i){
            const auto& frame=checkpoint.sampled_frames.at(checkpoint.hierarchy_frames.at(i));
            for(unsigned j=0;j<12;++j)
                Check(node->palette[i].components[j]==std::bit_cast<std::uint32_t>(frame[j+j/3]),
                      "checkpoint lost an animated bone in a sparse palette");
        }
    }
    Check(checkedNodes>0,"checkpoint test did not exercise a skinned node");
    const auto beforeRepeat=renderer->stats();
    const auto repeat=render(true);
    Check(repeat==second,"unchanged frozen actor pose changed GPU output");
    Check(renderer->stats().frozen_atomic_draws>beforeRepeat.frozen_atomic_draws,
          "unchanged pose contract did not render a frozen Atomic");
    Check(renderer->stats().frozen_pose_matrix_writes==beforeRepeat.frozen_pose_matrix_writes,
          "unchanged frozen actor pose rewrote live bone matrices");
    Check(render(true,true)==second,"queued skin used the producer's later animation pose");
    Check(render(true)==first,"frozen draw failed to restore the later live pose");
    if(model=="308"){
        // The worker must not move the live clock or publish a pose. Compare
        // against ordinary addTime, including a stale prediction after seek.
        constexpr float step=1.f/60.f;
        FrameWorker worker;
        std::vector<Matrix> serial,parallel;
        for(bool stale:{false,true}){
            playback.Seek(stale?.125f:0.f);
            playback.Advance(step);
            const float expectedTime=playback.Time();
            playback.SampleFrames(serial);
            playback.Seek(0.f);
            auto snapshot=playback.PrepareAdvance(step);
            Check(bool(snapshot.job),"original NPC did not offer a private interpolator");
            if(!worker.Submit([&]{snapshot.job->Compute();}))snapshot.job->Compute();
            worker.Wait();
            Check(playback.Time()==0.f,"speculative interpolation changed the live clock");
            if(stale)playback.Seek(.125f);
            playback.AdvancePrepared(step,snapshot.job.get());
            playback.SampleFrames(parallel);
            Check(snapshot.job->applied!=stale && playback.Time()==expectedTime && serial==parallel,
                  "NPC interpolator commit or stale fallback differs from serial playback");
        }
    }
    SetVulkanAtomicProfiling(backend,false);
    std::cout << "Original CPK actor " << model << "/" << clip << " Vulkan pixel readback passed for two poses\n";
}
}

int main(int argc, char** argv) try {
    CheckCutoutCoverage();
    CheckSortedRuns();
    {
        const std::uint8_t indices[]{153,2,0,255, 2,5,153,0};
        const float weights[]{.25f,.75f,0,0, .25f,.5f,.25f,0};
        std::vector<std::size_t> visited;
        pal4::vulkan::VisitSkinPalette(154,2,indices,weights,[&](auto i){visited.push_back(i);});
        Check(visited==std::vector<std::size_t>{153,2,5},"sparse palette lost or repeated a weighted bone");
    }
    Check(argc == 4, "usage: pal4-vulkan-actor-draw-test GAME_DATA VERT_SPV FRAG_SPV");
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO) == 0, SDL_GetError());
    struct SdlScope { ~SdlScope() { SDL_Quit(); } } sdl;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("PAL4 original actor Vulkan readback", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                         320, 240, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    Check(bool(window), SDL_GetError());
    auto host = CreateSdlHost(window.get());
    auto backend = CreateVulkanBackend(*host, argv[2], argv[3]);
    ArenaSource assets(argv[1]);
    auto actor = assets.ReadOriginalActorResource("gamedata\\PALActor\\101\\", "101", {}, true);
    PrepareActorInstanceRoot(actor);
    CheckAnimation(*backend,*host,actor,"101","J08");
    auto dancer = assets.ReadOriginalActorResource("gamedata\\PALActor\\308\\", "308", {}, true);
    PrepareActorInstanceRoot(dancer);
    CheckAnimation(*backend,*host,dancer,"308","C13");
    CheckLargePalette(*backend);
    CheckNpcBlendOriginal(*backend,actor);
    CheckOriginalHandEffect(*backend,assets,argv[1]);
    CheckOriginal495MissingTexture(*backend,assets);
    CheckObjectAmbient(*backend,assets);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
