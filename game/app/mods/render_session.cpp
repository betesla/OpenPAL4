#include "render_session.h"
#include "post_binding.h"
#include "dev_frame.h"
#include "mod_runtime.h"
#include "content_provider.h"
#include "dev_provider.h"
#include "render/vulkan/mods/stage_catalog.h"
#include "render/vulkan/mods/post_graph.h"
#include "app/sdl/launch_options.h"
#include "app/sdl/material_world.h"
#include "render/vulkan/mods/material.h"
#include "render/vulkan/mods/forward.h"
#include "render/vulkan/scene_inspector.h"
#include "render/vulkan/sdl_player_platform.h"
#include "render/vulkan/vulkan_frame_capture.h"
#include "core/effects/render_backend.h"
#include "core/saves/save_thumbnail_png.h"
#include <nlohmann/json.hpp>
#include <SDL.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <cmath>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace pal4::mods {
namespace {
using namespace portable;
using namespace vkmods;
using namespace std::filesystem;
using Json=nlohmann::json;
using Pixels=std::vector<std::uint8_t>;
using Point=std::array<float,3>;

std::vector<Module> SignedStages() {
    return ReadStages(Json::parse(DevRequest(R"({"op":"status"})")),GetContent);
}
std::shared_ptr<const PostGraph> SignedPost(bool* selected=nullptr){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.at("active").get<bool>() || status.at("lockSha256").get<std::string>().empty() ||
       !status.at("generation").get<std::uint64_t>())throw std::invalid_argument("render.post.inactive");
    const auto& lock=status.at("lock");
    std::vector<PostSource> sources;
    for(const auto& [key,owner]:lock.at("resources").items()){
        if(!key.starts_with("render/pass/"))continue;
        if(selected)*selected=true;
        if(sources.size()>=16)throw std::invalid_argument("render.post.pass-count");
        auto asset=GetContent(key);
        if(!asset || owner.get<std::string>()!=asset->package || asset->author.empty() || asset->digest.empty() ||
           asset->digest!=lock.at("packages").at(asset->package).at("digest").get<std::string>() ||
           asset->lock!=status.at("lockSha256").get<std::string>() || asset->generation!=status.at("generation").get<std::uint64_t>())
            throw std::invalid_argument("render.post.stale: "+key);
        sources.push_back({key,asset->package,std::move(asset->text)});
    }
    return CompilePostGraph(std::move(sources));
}
void Check(bool ok,const std::string& what) {
    if(!ok)throw std::runtime_error("scene review: "+what);
}
#ifdef _WIN32
Point Unit(Point v) {
    const float n=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    for(auto& a:v)a/=n;
    return v;
}
Point Cross(Point a,Point b) {
    return Unit({a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]});
}
void Image(const path& dest,Pixels& pixels) {
    for(size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(),800,600,32,3200,SDL_PIXELFORMAT_RGBA32),SDL_FreeSurface);
    Check(surface && !SDL_SaveBMP(surface.get(),reinterpret_cast<const char*>(dest.u8string().c_str())),"save bitmap");
}
std::size_t Changed(const Pixels& a,const Pixels& b) {
    Check(a.size()==b.size(),"dimensions changed");
    std::size_t count=0;
    for(size_t i=0;i<a.size();i+=4)
        if(a[i]!=b[i] || a[i+1]!=b[i+1] || a[i+2]!=b[i+2])++count;
    return count;
}
#endif
Options Config(const path& dir) {
    Options options;
    options.cache=dir/"shader-cache";
    if(auto mask=SDL_getenv("PAL4_VK_MOD_CAPS"))LimitCapabilities(options,mask);
    return options;
}
}

RenderSession::RenderSession(const path& root) {
    // A MOD-capable player can also run without a package profile. Only in
    // that case keep the built-in pipeline and skip signed stage resolution.
    if(!HasModRuntime())return;
    auto forward=GetContent("shader/forward");
    Check(forward.has_value(),"missing signed shader/forward");
    const auto spec=ReadForward(forward->package,"shader/forward",forward->text);
    auto initial=std::make_shared<const Program>(CompileForward(spec,{},Config(root)));
    const auto binding=GetContent("shader/target");
    try {
        auto chosen=initial;
        try {
            const auto selectionAsset=GetContent("render/selection");
            StageSelection selection;
            if(selectionAsset){
                if(selectionAsset->lock!=forward->lock || selectionAsset->generation!=forward->generation)
                    throw std::invalid_argument("render.selection.stale");
                selection=ReadStageSelection(Json::parse(selectionAsset->text));
            }
            // Legacy packages without selection or a target do not change the world.
            if(selectionAsset && selection.scope=="slot" && !binding)
                throw std::invalid_argument("render.selection.missing-slot");
            if(binding || (selectionAsset && selection.scope=="global")) {
                const auto modules=SignedStages();
                auto options=Config(root);options.lighting=selection.lighting;
                auto composed=std::make_shared<const Program>(CompileForward(spec,modules,options));
                for(const auto& reason:composed->disabled)std::cerr<<"render.degraded: "<<reason<<'\n';
                if(selection.scope=="global")chosen=composed;
                else {
                    if(!binding)throw std::invalid_argument("render.selection.missing-slot");
                    if(binding->lock!=forward->lock || binding->generation!=forward->generation)
                        throw std::invalid_argument("render.selection.stale-slot");
                    const auto target=Json::parse(binding->text);
                    if(!composed->order.empty()){
                        EnableSceneInspection(true);
                        StageMaterial(target.at("slot").get<std::string>(),composed);
                    }
                }
            }
        } catch(const std::exception& e) {
            // Required capability, conflict or bad source rejects the entire
            // local group. Keep the independently compiled signed base.
            diagnostic_=std::string("render.local.rejected: ")+e.what();
            std::cerr<<diagnostic_<<'\n';
#ifdef __ANDROID__
            __android_log_print(ANDROID_LOG_WARN,"PAL4Mods","render.rejected %s",e.what());
#endif
        }
        SetDefaultForward(chosen);
        bool hasPost=false;
        try {
            PublishPostGraph(SignedPost(&hasPost));
        }catch(const std::exception& e){
            if(!diagnostic_.empty())diagnostic_+="; ";
            diagnostic_+=std::string("render.post.rejected: ")+e.what();
            std::cerr<<"render.post.rejected: "<<e.what()<<'\n';
#ifdef __ANDROID__
            __android_log_print(ANDROID_LOG_WARN,"PAL4Mods","render.post.rejected %s",e.what());
#endif
        }
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_INFO,"PAL4Mods","render.forward owner=%s",forward->package.c_str());
#endif
        // Even an invalid initial graph can be corrected without a process restart.
#if defined(PAL4_ANDROID_MODS) && defined(PAL4_ANDROID_MOD_RENDER)
        // Start() checks ApplicationInfo.FLAG_DEBUGGABLE and the private marker.
        hasPost=hasPost && preview::SignedPostEnabled();
#elif defined(__ANDROID__)
        hasPost=false;
#endif
        if(hasPost && !BindPostCompiler(PostCompiler()))
            std::cerr<<"render.post.cold-only: compiler handshake unavailable\n";
        active_=true;
    } catch(...) { UndoMaterial(); EnableSceneInspection(false);throw; }
}
RenderSession::~RenderSession(){
    if(active_){ BindPostCompiler({}); PublishPostGraph({}); UndoMaterial(); SetDefaultForward({}); EnableSceneInspection(false); }
}

#ifdef _WIN32
int ReviewScene(vulkan::SdlPlayerPlatform& platform,const sdl_game::LaunchOptions& o) {
    Check(o.hidden && !o.samples,"requires hidden 1x surface");
    auto& host=platform.NativeHost();
    auto& backend=platform.Backend();
    auto& device=backend.device();
    auto modules=SignedStages();
    auto options=Config(o.save_root);
    const auto selectionAsset=GetContent("render/selection");
    const auto selection=selectionAsset ? ReadStageSelection(Json::parse(selectionAsset->text)) : StageSelection{};
    options.lighting=selection.lighting;
    const bool global=selectionAsset && selection.scope=="global";
    const auto source=GetContent("shader/forward");
    Check(source.has_value(),"missing signed forward shader");
    const auto spec=ReadForward(source->package,"shader/forward",source->text);
    auto program=std::make_shared<const Program>(CompileForward(spec,modules,options));
    auto warm=CompileForward(spec,modules,options);
    Check(warm.cacheHit && warm.words==program->words && !warm.words.empty(),"warm cache");
    Json report{{"coldMs",program->compileMs},{"coldCacheHit",program->cacheHit},{"warmMs",warm.compileMs},
                {"key",program->key},{"order",program->order},{"disabled",program->disabled},
                {"temporarySlots",program->plan.slots}};
    auto write=[&]{std::ofstream(o.logs/"review.json")<<report.dump(2);};
    write();
    EnableSceneInspection(true);
    struct Cleanup {~Cleanup(){PublishPostGraph({});UndoMaterial();SetDefaultForward({});EnableSceneInspection(false);}} cleanup;
    sdl_game::MaterialWorld world(backend,o.data,{},{});
    RenderCamera camera;
    camera.eye={-480,146,-144};camera.at=Unit({-.17702f,-.10894f,-.97816f});
    auto frame=[&](const char* name,bool pick=false,bool child=false){
        SDL_PumpEvents();
        camera.right=Cross({0,1,0},camera.at);camera.up=Cross(camera.at,camera.right);
        camera.nearPlane=5.f;camera.farPlane=44700.f;
        camera.viewWindow={.91556f,.91556f*.75f};
        SetScenePickPass(pick);
        std::string error;
        if(!device.setCamera(camera,error)||!device.beginFrame({157,185,213,255},error))throw std::runtime_error(error);
        SceneViewScope view("Q01/Q01","main");
        HeldSceneSnapshot snap;
        try{
            if(child){
                SceneViewScope mirror("Q01/Q01","mirror");
                bool refused=false;
                try{SceneViewScope deeper("Q01/Q01","recursive");}catch(const std::logic_error&){refused=true;}
                Check(refused,"recursion guard");
                world.Render();
                snap=mirror.Publish();
                view.Publish();
            }else{world.Render();snap=view.Publish();}
        }catch(...){
            if(device.endFrame(error))device.discardCompletedFrame(error);
            throw;
        }
        auto pixels=vulkan::CaptureAndPresent(host,device,800,600);
        Image(o.logs/(std::string(name)+".bmp"),pixels);
        host.WaitFrameSubmission();
        const auto timer=host.LastGpuTiming();
        report["frames"][name]={{"serial",snap->serial},{"materials",snap->materials.size()},
            {"view",snap->view},{"gpuMs",timer.sceneValid?Json(timer.sceneMs):Json(nullptr)}};
        write();
        return std::pair{std::move(pixels),snap};
    };
    // On the global path instantiate the real player session before drawing.
    // Capture and verify it before this review harness publishes its baseline.
    std::unique_ptr<RenderSession> configured;
    if(global)configured=std::make_unique<RenderSession>(o.save_root);
    auto [original,stock]=frame("bootstrap");
    const auto configuredStatus=GetDefaultForwardStatus();
    if(global)Check(configuredStatus.key==program->key && configuredStatus.requests==configuredStatus.generation &&
                    configuredStatus.error.empty(),"global player program was not installed");
    // The control frame has no stages. A named lighting choice only applies
    // to the signed stage set, not to the independent stock baseline.
    SetDefaultForward(std::make_shared<const Program>(CompileForward(spec,{},Config(o.save_root))));
    auto [base,first]=frame("baseline");
    const auto forward=GetDefaultForwardStatus();
    report["forward"]={{"origin",forward.origin},{"generation",forward.generation},{"installs",forward.installs},
                       {"error",forward.error},{"pixels",Changed(original,base)}};
    write();
    Check(forward.requests==forward.generation && !forward.origin.empty(),"signed default");
    if(global){
        report["global"]={{"installedKey",configuredStatus.key},{"expectedKey",program->key},
                          {"lighting",selection.lighting},{"origins",program->origins},
                          {"pixels",Changed(original,base)}};
        write();
        Check(Changed(original,base)>0,"global program changed no pixels");
    }else if(source->package=="pal4.base")Check(original==base,"default changed legacy pixels");
    if(auto graph=SignedPost()){
        PublishPostGraph(graph);
        auto composed=frame("post");
        auto repeat=frame("post-repeat");
        const auto observed=PostGraphStatus();
        auto& row=report["post"];
        row={{"order",graph->plan.order},{"origins",observed.origins},{"slots",graph->plan.slots},
             {"barriers",graph->plan.barriers.size()},{"bytes",observed.bytes},{"frames",observed.frames},
             {"error",observed.error},{"pixels",Changed(base,composed.first)},
             {"repeatPixels",Changed(composed.first,repeat.first)}};
        PublishPostGraph({});
        auto restored=frame("post-restored");
        row["restorePixels"]=Changed(base,restored.first);
        write();
        Check(observed.frames==2 && observed.error.empty() && observed.bytes &&
            composed.first==repeat.first && restored.first==base,"post graph installation, repeat or rollback");
    }
    if(program->order.empty()){
        if(source->package!="pal4.base")Check(Changed(original,base)>0,"replacement has no effect");
        SetDefaultForward({});
        auto back=frame("restored");
        Check(back.first==original,"forward rollback");
        report["verified"]=true;
        write();
        return 0;
    }
    auto [ids,pick]=frame("pick",true);
    struct Found {size_t count{};int x{},y{};const SceneMaterial* mat{};};
    std::map<std::string,Found> visible;
    for(size_t i=0;i<ids.size();i+=4) {
        if(auto hit=PickScenePixel(*pick,ids[i],ids[i+1],ids[i+2]);hit && !hit->sky) {
            auto& p=visible[hit->slot];
            if(!p.count++){p.mat=hit;p.x=int(i/4%800);p.y=int(i/4/800);}
        }
    }
    // The centre of the front door at the pinned 800x600 view, before any
    // knowledge of the BSP material index. Never substitute a different hit.
    constexpr int doorX=390,doorY=293;
    constexpr auto pixel=4*(doorY*800+doorX);
    const auto door=PickScenePixel(*pick,ids[pixel],ids[pixel+1],ids[pixel+2]);
    Check(door!=nullptr,"no door at fixed pixel");
    std::string slot=door->slot;
    std::ofstream slots(o.logs/"slots.tsv");
    for(const auto& [name,p]:visible){
        slots<<p.count<<'\t'<<p.x<<'\t'<<p.y<<'\t'<<p.mat->texture<<'\t'<<name<<'\n';
    }
    slots.close();
    if(auto target=GetContent("shader/target"))slot=Json::parse(target->text).at("slot").get<std::string>();
    Check(visible.contains(slot),"no matching picked slot");
    const auto& p=visible.at(slot);
    report["pick"]={{"x",door->slot==slot?doorX:p.x},{"y",door->slot==slot?doorY:p.y},{"slot",slot},{"texture",p.mat->texture},{"pixels",p.count},
                    {"object",p.mat->object},{"source",p.mat->source},{"shader",p.mat->shader}};
    write();
    Check(StageScenePatch("local.a",slot,{.2f,1,.45f}) && !StageScenePatch("local.b",slot,{1,0,0}),"local conflict");
    auto patch=frame("patch");
    Check(UndoScenePatch("local.a"),"undo patch");
    auto restored=frame("unpatch");
    report["patchPixels"]=Changed(base,patch.first);
    Check(Changed(base,patch.first)>0 && base==restored.first,"patch not isolated or not reversible");
    const auto request=StageMaterial(slot,program);
    auto lit=frame("composed");
    std::size_t clues{};
    for(size_t i=0;i<ids.size();i+=4){
        auto hit=PickScenePixel(*pick,ids[i],ids[i+1],ids[i+2]);
        if(hit && hit->slot==slot && lit.first[i]<96 && lit.first[i+1]>164 &&
           lit.first[i+2]>150 && (base[i+1]<164 || base[i+2]<150))++clues;
    }
    report["cluePixels"]=clues;
    auto status=GetMaterialStatus();
    report["activation"]={{"generation",status.generation},{"requested",request},{"hits",status.hits},
                          {"error",status.error},{"installs",status.installs},{"pixels",Changed(base,lit.first)}};
    write();
    Check(!status.pending && status.generation==request && status.hits && Changed(base,lit.first)>0,"shader not applied");
    for(auto& m:lit.second->materials)if(m.slot==slot)report["pick"]["composedShader"]=m.shader;
    const auto edited=UpdateMaterial({.12f,.03f,.1f});
    auto tuned=frame("parameters");
    auto next=GetMaterialStatus();
    Check(edited==next.generation && status.installs==next.installs && Changed(lit.first,tuned.first)>0,"parameters");
    auto broken=modules;
    auto enabled=std::find_if(broken.begin(),broken.end(),[&](const auto& m){
        return std::find(program->order.begin(),program->order.end(),m.key)!=program->order.end() &&
               options.capabilities.contains(m.capability);
    });
    Check(enabled!=broken.end(),"no enabled shader for rejection test");
    enabled->source+="\nBROKEN_MATERIAL";
    try{ (void)CompileForward(spec,broken,options); }
    catch(const std::exception& e){report["compilerDiagnostic"]=e.what();}
    auto retained=frame("rejected");
    Check(report.contains("compilerDiagnostic") && retained.first==tuned.first,"failed candidate replaced active graph");
    UndoMaterial();
    auto final=frame("restored");
    Check(base==final.first && first->serial!=final.second->serial && !first->materials.empty(),"inactive regression");
    auto thumb=EncodeSaveThumbnail(final.first);
    std::ofstream(o.logs/"thumbnail.png",std::ios::binary).write(reinterpret_cast<const char*>(thumb.data()),thumb.size());
    camera.eye={-578.465f,300,-30};camera.at=Unit({0,-.333f,-.943f});
    auto side=frame("second",false,true);
    Check(side.second->depth==1 && Changed(base,side.first)>0 && p.mat->slot==slot,"view lifetime");
    report["verified"]=true;
    write();
    return 0;
}
#endif
}
