#include "../../render/vulkan/atomic_submission.h"
#include "../../render/vulkan/librw_vulkan_device.h"
#include "../../render/vulkan/static_scene_queue.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "../../render/vulkan/vulkan_frame_capture.h"
#include "../../render/vulkan/vulkan_scene_renderer.h"
#include "core/scene/arena_source.h"
#include "core/scene/bsp_world_source.h"
#include "core/scene/scene_dff_source.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pal4::vulkan;
namespace {
void Check(bool ok, const std::string& message) { if (!ok) throw std::runtime_error(message); }

struct QueueProbe {
    std::vector<std::uint32_t>& order;
    int live{};
};
void RecordDff(QueueProbe& probe,const NativeDffItem& item){
    const auto appearance=item.Appearance();
    const auto id=static_cast<std::uint32_t>(item.atomic);
    Check(probe.live==17 && item.mesh==id%3 && item.foliagePass==1234+id,"indexed DFF ownership or mesh");
    Check(appearance.visible && appearance.color[0]==float(id) && appearance.modulate_material==bool(id%2) &&
          NativeDffItem::CanPack(appearance),"indexed DFF appearance snapshot");
    Check(item.serialCache==bool(id%2) && item.cutoff==.25f &&
          item.culling==pal4::portable::SceneCulling::clockwise,"indexed DFF pass state");
    probe.order.push_back(id);
}
void RecordBsp(QueueProbe& probe,const BspQueueItem& item){
    const auto& a=item.appearance;
    Check(probe.live==17 && a.visible && a.color[2]==float(item.index) &&
          a.modulate_material==false && a.sort_distance==float(item.index%11) &&
          std::signbit(a.uv[1][4]) && item.cutoff==.5f &&
          item.culling==pal4::portable::SceneCulling::counter_clockwise,"indexed BSP snapshot");
    probe.order.push_back(static_cast<std::uint32_t>(item.index));
}
void CheckStaticSceneQueue(){
    using namespace pal4::portable;
    using Snapshot=StaticSceneQueue<QueueProbe,NativeDffItem,RecordDff>;
    using Bsp=StaticSceneQueue<QueueProbe,BspQueueItem,RecordBsp>;
    DrawAppearance a{true,{1,1,1,1}};
    Check(NativeDffItem::CanPack(a) && !NativeDffItem{0,0,0,a.color,0,SceneCulling::none,{},false}.Appearance().modulate_material,
          "indexed DFF implicit modulation");
    a.uv[1][3]=.75f;
    Check(!NativeDffItem::CanPack(a),"indexed animated light UV");
    a.uv[1]=kIdentityUv;
    a.uv[0][4]=-0.f;
    Check(!NativeDffItem::CanPack(a),"indexed signed-zero UV");
    a.uv[0]=kIdentityUv;
    a.preserve_native_uv=true;
    Check(!NativeDffItem::CanPack(a),"indexed native UV");
    SceneRenderQueue queue;
    std::vector<GeometryQueueEntry> expected;
    std::vector<std::uint32_t> actual;
    auto owner=std::make_shared<QueueProbe>(QueueProbe{actual});
    std::weak_ptr<QueueProbe> live=owner;
    std::shared_ptr<Snapshot> snapshot;
    std::shared_ptr<Bsp> bsp;
    const auto scope=+[](const std::function<void()>& run){run();};
    for(std::uint32_t i=0;i<130;++i){
        const float distance=float(i%11);
        expected.push_back({i,distance});
        if(i%7==0){queue.Enqueue(distance,[&,i]{actual.push_back(i);});continue;}
        if(i==64){snapshot.reset();bsp.reset();} // A second traversal before flush.
        if(i%3==1){
            DrawAppearance state{true,{0.f,0.f,float(i),1.f}};
            state.modulate_material=false;state.sort_distance=distance;state.uv[1][4]=-0.f;
            Bsp::Append(bsp,owner,1,queue,scope,distance,{i,state,.5f,SceneCulling::counter_clockwise});
            continue;
        }
        Snapshot::Append(snapshot,owner,1,queue,scope,distance,
                         {i,i%3,1234+i,{float(i),1,1,1},.25f,SceneCulling::clockwise,bool(i%2),bool(i%2)});
    }
    owner->live=17;
    owner.reset();
    snapshot.reset();
    bsp.reset();
    Check(!live.expired(),"indexed DFF lost deferred owner");
    queue.Flush();
    Check(live.expired() && actual==OriginalGeometryQueueOrder(expected),"indexed DFF changed order or retained owner");
}

struct EngineScope {
    ~EngineScope() {
        if (rw::Engine::state == rw::Engine::Started) rw::Engine::stop();
        if (rw::Engine::state == rw::Engine::Opened) rw::Engine::close();
        if (rw::Engine::state == rw::Engine::Initialized) rw::Engine::term();
    }
};

struct ObservedSubmission {
    rw::vulkan::AtomicSubmission graphics;
    std::size_t count{};
    std::vector<std::array<float,4>>* vertices{};
    static void Submit(void* context, rw::Atomic* atomic, rw::vulkan::AtomicPipeline kind) {
        auto& self = *static_cast<ObservedSubmission*>(context);
        if(self.vertices){
            const auto& g=*atomic->geometry;
            for(int i=0;i<g.numVertices;++i)
                self.vertices->push_back({g.morphTargets[0].vertices[i].x,g.texCoords[0][i].u,
                                          g.texCoords[1][i].v,float(g.colors[i].red)});
        }
        self.graphics.submitAtomic(self.graphics.hostContext, atomic, kind);
        ++self.count;
    }
};
}

int main(int argc, char** argv) {
    if (argc != 6 && argc != 7) {
        std::cerr << "usage: pal4-vulkan-scene-draw-test GAME_DATA WORLD SCENE VERT_SPV FRAG_SPV [ENVIRONMENT]\n";
        return 2;
    }
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { std::cerr << SDL_GetError() << '\n'; return 1; }
    const auto quit = std::unique_ptr<void, void(*)(void*)>{reinterpret_cast<void*>(1), [](void*) {SDL_Quit();}};
    const auto window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>{
        SDL_CreateWindow("PAL4 Vulkan scene draw", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 320, 240,
                         SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN), SDL_DestroyWindow};
    try {
        CheckStaticSceneQueue();
        Check(bool(window), SDL_GetError());
        auto host = CreateSdlHost(window.get());
        auto device = CreateRenderDevice(*host);
        AtomicRaster raster(*host, *device, argv[4], argv[5]);
        AtomicSubmission submission(raster, *device);
        ObservedSubmission observed{submission.Callback()};
        EngineScope engine;
        Check(rw::Engine::init(), "librw init");
        rw::registerMeshPlugin();
        rw::registerHAnimPlugin();
        rw::registerSkinPlugin();
        rw::registerMatFXPlugin();
        rw::registerUVAnimPlugin();
        rw::registerUserDataPlugin();
        auto params = MakeLibrwVulkanOpenParams({&observed, ObservedSubmission::Submit});
        Check(rw::Engine::open(&params), "librw open");
        Check(rw::Engine::start(), "librw start");

        pal4::portable::ArenaSource assets(argv[1]);
        auto scene = argc == 7 ? assets.ReadOriginalEnvironment(argv[2], argv[3], argv[6])
                               : assets.ReadOriginalWorld(argv[2], argv[3]);
        Check(argc == 7 ? bool(scene.dff_source) : bool(scene.bsp_source), "original scene source was not retained");
        auto renderer = CreateVulkanSceneRenderer();
        renderer->Build(scene);
        Check(renderer->stats().triangles > 0, "scene has no triangles");
        Check(argc != 7 || renderer->stats().native_dff, "environment did not use original native DFF");
        if(argc==7 && std::string_view(argv[2])=="Q04" && std::string_view(argv[3])=="Q04C" && std::string_view(argv[6])=="clipNA"){
            Check(scene.dff_source->unattached_patch_atomics==std::vector<std::uint32_t>{303},"Q04C Patch stream ordinal");
            Check(renderer->stats().unattached_patch_atomics==1,"Q04C Patch control mesh count");
            auto ordinary=scene;auto noRights=std::make_shared<pal4::portable::SceneDffSource>(*scene.dff_source);
            noRights->unattached_patch_atomics.clear();ordinary.dff_source=noRights;
            bool rejected=false;try{auto test=CreateVulkanSceneRenderer();test->Build(ordinary);}catch(const std::exception&){rejected=true;}
            Check(rejected,"unrecognized point mesh must remain rejected");
            auto forged=scene;auto wrong=std::make_shared<pal4::portable::SceneDffSource>(*scene.dff_source);
            Check(!wrong->draws.empty(),"Q04C has no ordinary draws");wrong->unattached_patch_atomics.push_back(wrong->draws.front().atomic);forged.dff_source=wrong;
            rejected=false;try{auto test=CreateVulkanSceneRenderer();test->Build(forged);}catch(const std::exception&){rejected=true;}
            Check(rejected,"ordinary triangle Atomic must not be treated as Patch control mesh");
        }

        pal4::portable::RenderCamera camera;
        float radius = 1.f;
        for (std::size_t i = 0; i < 3; ++i) {
            camera.eye[i] = (scene.maximum[i] + scene.minimum[i]) * 0.5f;
            radius = std::max(radius, scene.maximum[i] - scene.minimum[i]);
        }
        camera.eye[2] -= radius * 1.5f;
        camera.farPlane = radius * 4.f;
        camera.viewWindow = {0.85f, 0.65f};
        std::string error;
        Check(device->setCamera(camera, error), error);
        Check(device->beginFrame({0, 0, 0, 255}, error), error);
        renderer->Render();
        Check(observed.count > 0, "scene never reached the real Vulkan Atomic recorder");
        const auto pixels=CaptureAndPresent(*host,*device,320,240);
        if(scene.bsp_source){
            const auto merged=observed.count;
            pal4::portable::SceneRenderOptions separate;
            separate.submission_observer=[](const auto&){};
            Check(device->beginFrame({0,0,0,255},error),error);
            renderer->Render({},separate);
            Check(pixels==CaptureAndPresent(*host,*device,320,240),"BSP batching changed frame pixels");
            Check(observed.count-merged>=merged,"BSP batching added submissions");
            std::cout<<"BSP separate="<<observed.count-merged<<" batched="<<merged<<" identical RGBA\n";
            observed.count=merged;
        }
        {
            using namespace pal4::portable;
            Scene probe{};
            auto source=std::make_shared<BspWorldSource>();
            source->sectors.resize(2);
            source->sectors[0].drawCount=source->sectors[1].drawCount=1;
            source->sectors[1].firstDraw=1;
            probe.bsp_source=source;
            // Reverse input ranges and leave a gap between them.
            probe.draws={{6,3,-1,-1,{1,1,1,1}},{0,3,-1,-1,{1,1,1,1}}};
            for(int i=0;i<9;++i){
                const float x=float(i);
                probe.vertices.push_back({{x,float(i%2),1},{x,0},{0,x+2},{float(i%2),1,1,1}});
            }
            auto test=CreateVulkanSceneRenderer();
            test->Build(probe);
            const auto run=[&](std::span<const DrawAppearance> appearance,bool separate,std::size_t expected){
                std::vector<std::array<float,4>> vertices;
                const auto before=observed.count;
                SceneRenderOptions options;
                if(separate)options.submission_observer=[](const auto&){};
                Check(device->beginFrame({0,0,0,255},error),error);
                observed.vertices=&vertices;
                test->Render(appearance,options);
                observed.vertices=nullptr;
                Check(observed.count-before==expected,"unexpected BSP batch count");
                Check(device->endFrame(error),error);
                Check(device->present(error),error);
                host->WaitIdle();
                observed.count=before;
                return vertices;
            };
            const auto reference=run({},true,2);
            Check(reference.size()==6 && run({},false,1)==reference,"BSP merge changed vertex order, UV or color");
            std::vector<DrawAppearance> appearance(2,DrawAppearance{true,{1,1,1,1}});
            appearance[1].visible=false;
            Check(run(appearance,false,1).size()==3,"merged an invisible BSP draw");
            appearance[1].visible=true;
            appearance[1].uv[0][4]=1;
            Check(run(appearance,false,2)==run(appearance,true,2),"merged animated BSP UVs");
        }
#ifdef __SWITCH__
        if(argc==7 && std::string_view(argv[2])=="Q01" && std::string_view(argv[3])=="N01" && std::string_view(argv[6])=="clipNA"){
            const auto before=submission.StaticDffCacheHits();
            Check(device->beginFrame({0,0,0,255},error),error);renderer->Render();
            Check(device->endFrame(error),error);Check(device->present(error),error);host->WaitIdle();
            Check(submission.StaticDffCacheHits()>before,"original Q01 DFF did not reuse any static mesh");
        }
#endif
        std::cout << argv[2] << '/' << argv[3] << " submitted " << observed.count
                  << " original-scene Atomic draws and presented one Vulkan frame\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
