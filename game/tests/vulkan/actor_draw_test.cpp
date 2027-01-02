#include "gpu_test_readback.h"
#include "../../render/librw/actor_palette_plan.h"
#include "../../render/librw/paired_faces.h"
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
#include <initializer_list>
#include <random>
#include <cmath>
#include <rw.h>

#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
void Check(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

// Forward to the same Vulkan dispatcher while making the pipeline observable.
// A warmed native packet must fall back rather than bypass this replacement.
struct SkinPipelineProbe {
    rw::ObjPipeline* pipeline=rw::skinGlobals.pipelines[rw::PLATFORM_VULKAN];
    inline static void (*previous)(rw::ObjPipeline*,rw::Atomic*){};
    inline static unsigned calls{};
    SkinPipelineProbe(){
        Check(pipeline && pipeline->impl.render,"missing Vulkan skin pipeline");
        previous=pipeline->impl.render;
        calls=0;
        pipeline->impl.render=[](rw::ObjPipeline* p,rw::Atomic* a){++calls;previous(p,a);};
    }
    ~SkinPipelineProbe(){pipeline->impl.render=previous;}
};

void CheckPairedFaces(){
    // Q06H/A: distinct vertex IDs and normals at the same position.
    rw::V3d points[]={{0,0,0},{0,0,0},{1,0,0},{1,0,0},{0,1,0},{0,1,0},{1,1,0},{1,1,0}};
    rw::Triangle triangles[]={{{4,6,0},0},{{5,1,7},0},{{2,0,6},0},{{3,7,1},0}};
    const std::span<const rw::Triangle> faces(triangles);
    const std::span<const rw::V3d> vertices(points);
    const auto paired=[&]{return pal4::graphics::HasPairedFaces(faces,vertices);};
    Check(paired(),"ice pane lost its reversed faces");
    Check(!pal4::graphics::HasPairedFaces(faces.first(3),vertices),"unpaired face culled");
    std::swap(triangles[3].v[0],triangles[3].v[1]);
    Check(!paired(),"same winding counted as a backface");
    triangles[3]={{7,1,3},1};
    Check(!paired(),"distinct materials paired");
    triangles[3].matId=0;
    Check(paired(),"rotated reverse winding missed");
    points[3].z=.01f;
    Check(!paired(),"separate layers paired");
    triangles[3].v[2]=99;
    Check(!paired(),"invalid vertex paired");
}

void CheckBoneProjection(){
    rw::Matrix source{};
    source.right={-0.f,2.f,-3.f};
    source.up={4.f,-5.f,6.f};
    source.at={7.f,8.f,-9.f};
    source.pos={std::bit_cast<float>(0x7fc01234u),-11.f,12.f};
    source.flags=rw::Matrix::IDENTITY;
    source.pad1=1;source.pad2=2;source.pad3=0xffffffffu;
    rw::Matrix projected=source;
    pal4::portable::Matrix numeric{};
    pal4::graphics::ProjectActorBone(source,projected,numeric);
    using Words=std::array<std::uint32_t,16>;
    auto expected=std::bit_cast<Words>(source);
    expected[3]=expected[7]=expected[11]=expected[15]=0;
    Check(std::bit_cast<Words>(projected)==expected,"skin projection changed XYZ or retained flags");
    expected[15]=std::bit_cast<std::uint32_t>(1.f);
    Check(std::bit_cast<Words>(numeric)==expected,"numeric projection changed XYZ or homogeneous lanes");
}

void CheckPaletteWrites(){
    std::array<unsigned,256> sparse{},first{},second{};
    std::array<unsigned,6> dense{};
    std::array<unsigned,4> unused{};
    for(unsigned i=0;i<first.size();++i){first[i]=1000+i;second[i]=2000+i;}
    auto* a=sparse.data();auto* b=dense.data();auto* c=unused.data();
    pal4::graphics::ActorPaletteWrites<unsigned> targets;
    {
        const std::array<std::uint8_t,2> selected{255,3};
        const std::array<std::uint8_t,3> half{4,3,1};
        targets.Bind(a,sparse.size(),selected);
        targets.Bind(b,dense.size(),half);
        targets.Bind(c,unused.size(),{});
    }
    Check(targets.Size()==256 && targets.Publish(first,true)==266,"incomplete initial palette publication");
    Check(sparse==first && dense[0]==1000 && unused[3]==1003,"initial unused bones were not populated");
    Check(targets.Publish(second,false)==8,"sparse publish wrote the wrong number of rows");
    for(unsigned i=0;i<sparse.size();++i)
        Check(sparse[i]==(i==255||i==3?second[i]:first[i]),"sparse publish wrote the wrong destination");
    Check(std::equal(dense.begin(),dense.end(),second.begin()) && unused[3]==1003,"dense threshold or empty influence set changed");
    sparse.fill(0);dense.fill(0);unused.fill(0);
    Check(targets.Publish(second,true)==266 && sparse==second && dense[1]==2001 && unused[2]==2002,
          "checkpoint restore did not refresh all independent node palettes");
}

void CheckPaletteViews(){
    std::array<unsigned,4> pose{11,22,33,44},longNode{};
    std::array<unsigned,2> shortNode{};
    auto* a=longNode.data();auto* b=shortNode.data();
    {
        pal4::graphics::ActorPaletteWrites<unsigned> targets;
        const auto left=targets.Bind(a,longNode.size(),{});
        const auto right=targets.Bind(b,shortNode.size(),{});
        targets.Share(pose);
        Check(a==pose.data() && b==a && a[3]==44 && b[1]==22,"skin prefixes were not shared");
        pose[1]=55;
        Check(targets.Detach(right)==2 && b==shortNode.data() && b[1]==55,"short skin lost current pose");
        b[1]=77;
        Check(targets.Detach(right)==0 && b[1]==77 && a[1]==55,"nested skin write leaked to sibling");
        Check(targets.Detach(left)==4 && longNode==pose && b[1]==77,"independent skin writes collided");
        targets.Share(pose);
        Check(a==b && a[1]==55,"full update failed to rebind private skin");
        targets.ResetViews();
        Check(a==longNode.data() && b==shortNode.data(),"checkpoint restore kept a borrowed pointer");
        targets.Share(pose);
        Check(targets.Publish(pose,false)==6 && a==longNode.data() && b==shortNode.data() && b[1]==55,
              "private fallback did not initialize all bones");
        targets.Share(pose);
    }
    Check(a==longNode.data() && b==shortNode.data(),"palette owner destruction left borrowed pointers");
}

void CheckPalettePlan(){
    using Plan=pal4::graphics::ActorPalettePlan;
    std::array<Plan::Bind,5> binds{};
    binds[1].first=1;                    // Different frame, same inverse.
    binds[3].second[0]=0x80000000u;      // -0 and +0 cannot be coalesced.
    binds[4].second[15]=0x7fc00001u;     // Even the final word participates.
    Plan plan;
    {
        Plan::Index index;
        const auto add=[&](std::initializer_list<std::uint8_t> bones){
            return plan.Append(index,{bones.begin(),bones.size()},[&](auto b){return binds.at(b);});
        };
        Check(add({0,1})==0 && add({2,1})==0,"equal palette ranges were not shared");
        Check(add({1,0})==6 && add({3,4,2})==12 && add({0,0})==21,
              "reordered or partially shared palette lost its contiguous range");
        Check(add({})==27 && plan.References()==11 && plan.RowCount()==27,"logical palette size changed");
    }
    using Row=std::array<std::uint32_t,4>;
    std::vector<Row> rows;rows.reserve(plan.RowCount());
    for(unsigned pose:{10u,20u}){
        rows.clear();unsigned products=0;
        const auto row=[&](const Plan::Bind& b,unsigned axis){
            return Row{b.first,b.second.front(),b.second.back(),pose+axis};
        };
        plan.Prepare(rows,[&](const auto& b){
            ++products;
            for(unsigned axis=0;axis<3;++axis)rows.push_back(row(b,axis));
            return true;
        });
        Check(products==4 && rows.size()==27,"palette computed repeated products");
        std::size_t i=0;
        for(unsigned b:{0,1,1,0,3,4,2,0,0})for(unsigned axis=0;axis<3;++axis)
            Check(rows.at(i++)==row(binds[b],axis),"palette order or pose lifetime changed");
    }
    rows.clear();
    plan.Prepare(rows,[&](const auto& b){if(b.first)return false;rows.resize(3);return true;});
    Check(rows.empty(),"failed palette preparation exposed a partial range");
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
    const auto render = [&](bool drawActor, bool advanceAfterQueue=false, bool observe=false,
                            bool overlappingView=false, bool tint=false, const Matrix* laterRoot=nullptr) {
        if (!device.beginFrame({0,0,0,255}, error)) throw std::runtime_error(error);
        if (drawActor) {
            SceneRenderQueue queue;
            ActorRenderOptions options;
            options.alpha_queue = &queue;
            std::vector<DrawAppearance> styles;
            if(tint){
                styles.resize(actor.mesh.draws.size());
                for(std::size_t i=0;i<styles.size();++i){
                    auto& style=styles[i];
                    style.visible=i%7!=0;
                    style.color={.65f,(i/8)%2?.8f:.35f,.5f,1.f};
                }
                options.atomic_appearance=[&](const ActorAtomicContext&)->std::span<const DrawAppearance>{return styles;};
            }
            std::size_t callbackCount{},nextAtomic{};
            if(observe)options.submission_observer=[](const SceneSubmission&){};
            if(observe && overlappingView){
                // Abort on the first callback, before queuing any draws. The
                // real dispatch guard must reject rebinding, then unwind so
                // both views below can render normally in this same frame.
                struct AbortCallback {};
                auto probe=options;
                probe.atomic_appearance=[&](const ActorAtomicContext&)->std::span<const DrawAppearance>{
                    try{renderer->SetFrustumCallbacks(false);}
                    catch(const std::logic_error&){throw AbortCallback{};}
                    throw std::runtime_error("8452 accepted reentrant callback rebinding");
                };
                bool aborted=false;
                try{renderer->Render({},probe);}catch(const AbortCallback&){aborted=true;}
                Check(aborted,"8452 did not forward the saved callback exception");
                options.atomic_appearance=[&](const ActorAtomicContext& context)->std::span<const DrawAppearance>{
                    Check(context.atomic>=nextAtomic && context.atomic<stats.original_alpha_queue.size(),
                          "borrowed callback context did not track original Atomic order");
                    nextAtomic=context.atomic+1;
                    ++callbackCount;
                    const auto position=context.camera_position();
                    Check(context.world_matrix()==context.world_matrix() && position==context.camera_position(),
                          "repeated synchronous getters changed an unmodified pose or camera");
                    return {};
                };
            }
            renderer->Render({}, options);
            if(observe && overlappingView)Check(callbackCount>0,"no callbacks after an interrupted dispatch");
            for(auto& style:styles)style.visible=false;
            if(advanceAfterQueue)playback.Seek(0.f);
            if(laterRoot)renderer->SetInstanceMatrix(*laterRoot);
            if(overlappingView){
                // A later view gets a different animation time and completely
                // hidden materials while the first queue still owns its pose.
                // Recycling the first pose would overwrite styles/indices.
                SceneRenderQueue other;
                ActorRenderOptions hidden;
                hidden.alpha_queue=&other;
                std::vector<DrawAppearance> invisible(actor.mesh.draws.size());
                for(auto& draw:invisible)draw.visible=false;
                renderer->Render(invisible,hidden);
                other.Clear();
            }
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
    if(model=="308"){
        const auto tinted=render(true,false,false,false,true);
        Check(tinted!=clear && tinted!=second,"tinted skin did not exercise the frozen material");
        {
            SkinPipelineProbe probe;
            Check(render(true,false,false,false,true)==tinted && probe.calls>100,
                  "warm packet bypassed the custom pipeline or changed sorted skin output");
        }
        Check(render(true)==second,"packet leaked a temporary tint or an index mask");
    }
    Check(render(true,true)==second,"queued skin used the producer's later animation pose");
    Check(render(true)==first,"frozen draw failed to restore the later live pose");
    for(bool observer:{false,true}){
        playback.Seek(.25f);
        Check(render(true,true,observer,true)==second,"later view overwrote a pending skin snapshot");
        Check(render(true)==first,"overlapping actor snapshots leaked pose or appearance");
    }
    renderer->SetFrustumCallbacks(false);
    Check(render(true,true,false,true)==first && render(true)==first,
          "non-callback queue scratch leaked candidates or hidden materials");
    {
        std::vector<DrawAppearance> invalid(actor.mesh.draws.size());
        Check(!invalid.empty(),"original actor is missing test materials");
        for(auto& draw:invalid)draw.color={1,1,1,1};
        invalid.back().uv[0][5]=std::numeric_limits<float>::quiet_NaN();
        bool rejected=false;
        try{renderer->Render(invalid);}catch(const std::runtime_error& failure){
            rejected=std::string_view(failure.what())=="actor renderer: non-finite material UV";
        }
        Check(rejected,"identity UV fast path missed a non-finite translation");
    }
    renderer->SetFrustumCallbacks(true);
    if(model=="308"){
        // The worker must not move the live clock or publish a pose. Compare
        // against ordinary addTime, including a stale prediction after seek.
        constexpr float step=1.f/60.f;
        FrameWorker worker;
        std::vector<Matrix> serial,parallel;
        enum class Prediction { normal, stale, restored };
        for(auto test:{Prediction::normal,Prediction::stale,Prediction::restored}){
            const bool stale=test==Prediction::stale;
            const bool restored=test==Prediction::restored;
            const float start=restored ? .125f : 0.f;
            playback.Seek(stale ? .125f : start);
            playback.Advance(step);
            const float expectedTime=playback.Time();
            playback.SampleFrames(serial);
            playback.Seek(start);
            auto snapshot=playback.PrepareAdvance(step);
            Check(bool(snapshot.job),"original NPC did not offer a private interpolator");
            // An earlier NPC can change this actor before the worker runs.
            // Restore the initial pose only after Compute: both interpolation
            // and commit validation must use the private pre-step frames.
            if(restored)playback.Seek(.25f);
            if(!worker.Submit([&]{snapshot.job->Compute();}))snapshot.job->Compute();
            worker.Wait();
            Check(playback.Time()==(restored ? .25f : start),"speculative interpolation changed the live clock");
            if(restored)playback.Seek(start);
            if(stale)playback.Seek(.125f);
            playback.AdvancePrepared(step,snapshot.job.get());
            playback.SampleFrames(parallel);
            Check(snapshot.job->applied!=stale && playback.Time()==expectedTime && serial==parallel,
                  "NPC interpolator commit or stale fallback differs from serial playback");
        }
        // Exercise overlapping frozen submissions after private interpolation
        // has enabled the shared render palette for this actor.
        playback.Seek(.25f);
        Check(render(true,true,false,true)==second,"shared skin changed older queued pixels");
        Check(render(true)==first,"shared skin failed to restore the live pose");
        // Q04C's C01 loops end together. Compare an incremental finish
        // after a worker commit with a second, zero-delta absolute seek
        // (always a full reset and rescan), including the switch back to C13.
        const auto samePose=[](const ActorRuntimeState& a,const ActorRuntimeState& b){
            if(a.native.interpolators!=b.native.interpolators ||
               a.native.hierarchy_matrices!=b.native.hierarchy_matrices ||
               a.sampled_frames.size()!=b.sampled_frames.size())return false;
            using Bits=std::array<std::uint32_t,16>;
            for(std::size_t i=0;i<a.sampled_frames.size();++i)
                if(std::bit_cast<Bits>(a.sampled_frames[i])!=std::bit_cast<Bits>(b.sampled_frames[i]))return false;
            return true;
        };
        for(const auto* action:{"C01","C13"}){
            Check(playback.Select(action),"missing dancer endpoint test clip");
            const auto duration=playback.Duration();
            playback.Seek(duration-.0625f);
            auto snapshot=playback.PrepareAdvance(step);
            Check(bool(snapshot.job),"missing pre-end private animation step");
            snapshot.job->Compute();
            playback.AdvancePrepared(step,snapshot.job.get());
            Check(snapshot.job->applied,"pre-end animation step did not use the worker cursor");
            const auto beforeEnd=renderer->CaptureRuntimeState();
            playback.Seek(duration);
            const auto endpoint=renderer->CaptureRuntimeState();
            Check(endpoint.native.interpolators[0] &&
                  endpoint.native.interpolators[0]->time==std::bit_cast<std::uint32_t>(duration),
                  "lost the exact animation endpoint");
            playback.Seek(duration);
            const auto reference=renderer->CaptureRuntimeState();
            Check(samePose(endpoint,reference),"incremental endpoint changed key pairs, clock or pose bits");
            auto resumed=backend.createActor();
            resumed->RestoreRuntimeState(actor,beforeEnd);
            auto consume=resumed->OriginalAnimationConsumer();
            consume({ActorPoseOperation::set_time,ActorPoseInterpolator::target,nullptr,duration});
            consume({ActorPoseOperation::update_matrices});
            Check(samePose(resumed->CaptureRuntimeState(),reference),"restored endpoint differs from full reset");
            playback.Seek(0.f);
            const auto start=renderer->CaptureRuntimeState();
            playback.SetRestart(true);
            playback.Seek(duration-.0625f);
            playback.Advance(.125f);
            Check(samePose(renderer->CaptureRuntimeState(),start),"endpoint finish bypassed loop rewind");
        }
        // Change only the root: bone publication and material flags are
        // still current, but the queued packet must use its earlier LTM.
        playback.Seek(.25f);
        const auto unshifted=render(true,false,false,false,true);
        const Matrix shifted{1,0,0,0,0,1,0,0,0,0,1,0,radius*.35f,0,0,1};
        Check(render(true,false,false,false,true,&shifted)==unshifted,
              "queued packet ignored an independent root change");
        const auto moved=render(true,false,false,false,true);
        Check(moved!=unshifted && moved!=clear,"frozen packet did not restore the new root");
        SkinPipelineProbe probe;
        Check(render(true,false,false,false,true)==moved && probe.calls>100,
              "shifted live root differs from the full callback path");
    }
    SetVulkanAtomicProfiling(backend,false);
    std::cout << "Original CPK actor " << model << "/" << clip << " Vulkan pixel readback passed for two poses\n";
}
}

int main(int argc, char** argv) try {
    CheckPairedFaces();
    CheckBoneProjection();
    CheckPaletteWrites();
    CheckPaletteViews();
    CheckPalettePlan();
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
