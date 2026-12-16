#include "gpu_test_readback.h"
#include "effect_replay.h"
#include "effect_queue_replay.h"
#include "hef_capture.h"
#include "effect_battle_background.h"
#include "../../render/vulkan/sdl_vulkan_host.h"
#include "../../render/vulkan/vulkan_backend.h"
#include "../../render/vulkan/vulkan_render_device.h"
#include "core/effects/effect_group_renderer.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_range_random.h"
#include "core/effects/native_effect_sound.h"
#include "core/effects/portable_effect_camera_object.h"
#include "core/objects/game_camera.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "core/session/gameplay_crt_random.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace pal4::portable;
using namespace pal4::vulkan;

namespace {
constexpr int width = 800, height = 600;
constexpr unsigned samples[] = {100,300,600,1000,1500,2500,4000};
// Recheck fast action, scene-camera transitions and late casts without
// changing the standard seven-frame report or the fixed simulation step.
constexpr unsigned extended[] = {100,200,300,400,600,800,1000,1500,2500,3000,
    3300,3500,3700,3800,3900,4000,4100,4200,4400,5000,5500,6000,6500};
constexpr auto motion=[]{
    std::array<unsigned,72> times{};
    std::size_t i{};
    for(unsigned t=45;t<=87;++t)times[i++]=t*1000/60;
    times[i++]=1500;
    times[i++]=1600;
    for(unsigned t=192;t<=270;t+=3)times[i++]=t*1000/60;
    return times;
}();
void Check(bool ok, const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

// Isolated visual preview: no mixer, combat actors, scripts or combat time scaling.
struct MutedSound final : pal4::INativeEffectSound {
    std::uint32_t Play(std::string_view,bool,bool,const std::array<float,3>&,float,float) override{return 0;}
    bool Exists(std::uint32_t) override{return false;}
    bool Playing(std::uint32_t) override{return false;}
    bool Stop(std::uint32_t) override{return false;}
    bool SetPosition(std::uint32_t,const std::array<float,3>&) override{return false;}
};

void Save(const fs::path& file, std::vector<std::uint8_t>& rgb) {
    Check(rgb.size()==width*height*3, "unexpected RGB extent");
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> surface(
        SDL_CreateRGBSurfaceWithFormatFrom(rgb.data(),width,height,24,width*3,SDL_PIXELFORMAT_RGB24),
        SDL_FreeSurface);
    Check(bool(surface), SDL_GetError());
    const auto path=file.u8string();
    Check(SDL_SaveBMP(surface.get(),reinterpret_cast<const char*>(path.c_str()))==0, SDL_GetError());
}

struct Batch {
    Host& host;
    RenderBackend& backend;
    GpuTestReadback& readback;
    EffectDocuments& documents;
    const EffectMemberReader& read;
    const fs::path& out;
    std::ostream& log;
    std::span<const unsigned> targets;
    float offset_y;
    fs::path replay;
    std::unique_ptr<pal4::test::EffectBattleBackground> battle;

    std::uint32_t RenderFrame(const fs::path& path,EffectGroupRenderer* effects,bool& visible) {
        auto& device=backend.device();
        if(battle)battle->Synchronize();
        std::string error;
        Check(device.beginFrame({0,0,0,255},error),error);
        std::uint32_t triangles{};
        try {
            if(battle)battle->Draw();
            if(effects)triangles=effects->Draw();
        } catch (...) {
            if(device.endFrame(error)) device.discardCompletedFrame(error);
            host.WaitIdle();
            throw;
        }
        Check(device.endFrame(error),error);
        readback.Record();
        Check(device.present(error),error);
        host.WaitIdle();
        auto rgb=readback.ReadRgb();
        Save(path,rgb);
        visible=std::any_of(rgb.begin(),rgb.end(),[](auto c){return c!=0;});
        return triangles;
    }

    void Capture(const std::string& name) {
        Check(!name.empty() && name!="." && name!=".." &&
              name.find_first_of("/\\:\t\r\n")==std::string::npos, "invalid effect stem");
        const auto folder=out/fs::u8path(name);
        fs::create_directories(folder);
        auto& device=backend.device();
        const auto schedule=replay.empty() ? pal4::test::EffectSchedule::Fixed(targets)
            : pal4::test::EffectSchedule::Read(replay/fs::u8path(name)/"replay.tsv");
        GameCameraSystem camera;
        camera.SetParameters(0,schedule.target,{0,0,0},250);
        const auto pose=camera.RenderPose(4.f/3.f);
        std::string error;
        Check(device.setCamera(pose,error),error);
        if(battle && fs::is_regular_file(replay/fs::u8path(name)/"control.png")){
            bool visible{};
            RenderFrame(folder/"control.bmp",nullptr,visible);
            Check(visible,"empty battle background");
        }

        unsigned ms{}, messages{}, scaleRequests{};
        std::uint32_t cameras{};
        EffectTextures textures([&](std::string_view member){
            auto data=read(member);
            if (!data && member.ends_with(".dff"))
                std::cerr<<name<<": missing source model "<<member<<'\n';
            return data;
        });
        ParticleCounts particles;
        EffectObjectCounts objects;
        MutedSound sound;
        const auto epoch=[&]{return schedule.epoch+ms/1000;};
        GameplayCrtRandom random(epoch);
        random.Seed(schedule.crt);
        EffectRangeRandom ranges(schedule.range,[&]{return schedule.range;});
        std::uint32_t now=schedule.steps.front().clock;
        auto clock=std::make_shared<const std::function<std::uint32_t()>>([&]{return now;});
        std::unique_ptr<IEffectCameraObjectRenderFactory> factory;
        EffectPlayback playback([&](auto n){return ReadEffectPlan(*documents.Load(n));},
            textures,random,particles,objects,&sound,&ranges,nullptr,clock);
        factory=backend.createEffectCameraHosts(playback.GroupToken(),cameras);
        Check(bool(factory),"missing Vulkan camera host");
        playback.BindCameraHosts(*factory);
        playback.SetSceneCamera(pose);
        playback.BindMessageListener(&messages,[&](auto,std::string_view){++messages;});
        playback.BindScaleReceiver(&scaleRequests,[&](std::int32_t,float){++scaleRequests;});
        EffectGroupRenderer renderer(backend);
        renderer.BindPlayback(playback);
        const auto issue=playback.SupportIssue(name);
        Check(issue.empty(),"unsupported: "+issue);
        auto origin=schedule.target;
        origin[1]+=replay.empty() ? offset_y : schedule.offset_y;
        origin[2]+=1;
        const auto handle=playback.CreateAt(name,origin,1,false);
        Check(playback.Contains(handle),"could not start effect");
        const auto earlier=replay.empty() ? ScopedEffectQueueOrder::Earlier{}
            : pal4::test::ReadQueueOrder(replay/fs::u8path(name)/"nested.tsv",*playback.Dialog(handle));
        const ScopedEffectQueueOrder queueOrder(earlier);
        std::ofstream trace(folder/"camera.tsv");
        trace.exceptions(std::ios::failbit|std::ios::badbit);
        trace.precision(std::numeric_limits<float>::max_digits10);
        trace<<"tick\tms\teye_x\teye_y\teye_z\tat_x\tat_y\tat_z\n";
        std::ofstream rng(folder/"rng.tsv");
        rng.exceptions(std::ios::failbit|std::ios::badbit);
        rng<<"ms\tcrt\trange\tcrt_draws\trange_draws\tseeds\tseed\ttarget\n";
        unsigned tick{};
        for(const auto& step:schedule.steps){
            ms=step.elapsed;
            now=step.clock;
            playback.SetSceneCamera(device.observedCamera().value_or(pose));
            playback.Advance(step.delta);
            // The Q01 fixture holds its script camera. Inherited offsets act
            // on its last frame until a camera task explicitly restores it.
            factory->ApplyPendingCameraOverrides(device);
            const auto applied=device.observedCamera().value_or(pose);
            trace<<++tick<<'\t'<<ms;
            for(float v:applied.eye)trace<<'\t'<<v;
            for(float v:applied.at)trace<<'\t'<<v;
            trace<<'\n';
            const auto state=random.Snapshot(); // Observe, never correct the stream from a reference frame.
            rng<<ms<<'\t'<<state.state<<'\t'<<ranges.State()<<'\t'<<state.draws<<'\t'
               <<ranges.Draws()<<'\t'<<state.seeds<<'\t'<<state.seed<<'\t'<<step.target<<'\n';
            if(!step.target)continue;
            renderer.PrepareFromCamera(playback,device.observedCamera().value_or(pose));
            bool visible{};
            const auto triangles=RenderFrame(folder/(std::to_string(step.target)+".bmp"),&renderer,visible);
            log<<name<<'\t'<<step.target<<'\t'<<(visible?"visible":playback.Contains(handle)?"blank":"ended")
               <<'\t'<<triangles<<'\t'<<messages<<'\t'<<scaleRequests<<'\t'<<cameras<<"\t\n";
        }
        playback.Clear();
        factory->ApplyPendingCameraOverrides(device);
    }
};
}

int main(int argc,char** argv) try {
    constexpr auto usage="usage: pal4-vulkan-effect-capture GAME_DATA VERT_SPV FRAG_SPV LIST_UTF8 OUT [--extended | --motion | --replay ORIGINAL_DIR | --hef ORIGINAL_DIR] [--offset-y INTEGER] [--battle-m01]";
    Check(argc>=6,usage);
    std::span<const unsigned> targets=samples;
    fs::path replay;
    int offset_y=1;
    bool offset_given=false,hef=false,battle=false;
    for(int i=6;i<argc;++i){
        const std::string_view option=argv[i];
        if(option=="--battle-m01"){
            Check(!battle,usage);
            battle=true;
        }else if(option=="--extended" || option=="--motion"){
            Check(replay.empty() && targets.data()==samples,usage);
            targets=option=="--extended" ? std::span<const unsigned>(extended) : std::span<const unsigned>(motion);
        }
        else if((option=="--replay" || option=="--hef") && i+1<argc){
            hef=option=="--hef";
            Check(replay.empty() && targets.data()==samples,usage);
            Check(!offset_given,usage);
            replay=argv[++i];
            Check(fs::is_directory(replay),usage);
        }
        else if(option=="--offset-y" && i+1<argc){
            Check(replay.empty() && !offset_given,usage);
            offset_given=true;
            const std::string_view value=argv[++i];
            const auto end=value.data()+value.size();
            const auto result=std::from_chars(value.data(),end,offset_y);
            Check(result.ec==std::errc{} && result.ptr==end,usage);
        }else throw std::invalid_argument(usage);
    }
    Check(!battle || (!hef && !replay.empty()),usage);
    std::ifstream archive(ResolveOriginalPath(fs::path(argv[1])/"effect.cpk"),std::ios::binary);
    Check(bool(archive),"missing effect.cpk");
    PackageReader package(archive);
    const EffectMemberReader read=[&](auto n){return package.ReadIfPresent(n);};
    EffectDocuments documents(read);
    std::ifstream list(argv[4]);
    Check(bool(list),"cannot open effect list");
    const fs::path out=argv[5];
    fs::create_directories(out);
    std::ofstream log(out/"capture.tsv");
    log.exceptions(std::ios::failbit|std::ios::badbit);
    log<<"stem\tms\tstatus\ttriangles\tmessages\tscale_requests\tcamera_objects\terror\n";
    SDL_SetMainReady();
    Check(SDL_Init(SDL_INIT_VIDEO)==0,SDL_GetError());
    struct Quit{~Quit(){SDL_Quit();}} quit;
    const std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("PAL4 effect capture",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,
                         width,height,SDL_WINDOW_VULKAN|SDL_WINDOW_HIDDEN),SDL_DestroyWindow);
    Check(bool(window),SDL_GetError());
    auto host=CreateSdlHost(window.get());
    auto backend=CreateVulkanBackend(*host,argv[2],argv[3]);
    Check(host->extent().width==width && host->extent().height==height,"unexpected viewport");
    GpuTestReadback readback(*host);
    readback.Allocate();
    Batch batch{*host,*backend,readback,documents,read,out,log,
        targets,
        static_cast<float>(offset_y),replay,{}};
    if(battle)batch.battle=std::make_unique<pal4::test::EffectBattleBackground>(*backend,fs::path(argv[1]));
    std::unique_ptr<ArenaSource> weapons;
    if(hef)weapons=std::make_unique<ArenaSource>(fs::path(argv[1]));
    unsigned count{},failed{};
    for(std::string name;std::getline(list,name);) {
        if(name.starts_with("\xef\xbb\xbf")) name.erase(0,3);
        if(name.ends_with('\r')) name.pop_back();
        if(name.empty())continue;
        SDL_PumpEvents();
        std::cout<<++count<<" "<<name<<std::endl;
        try {
            if(hef){
                Check(name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==name.npos,
                      "invalid HEF name");
                pal4::test::CaptureHef(*host,*backend,readback,*weapons,read,replay/name,out,name,log);
            }else batch.Capture(name);
        } catch(const std::exception& e) {
            ++failed;
            std::string detail=e.what();
            for(auto& c:detail)if(c=='\n'||c=='\r'||c=='\t')c=' ';
            log<<name<<"\t-\terror\t-\t-\t-\t-\t"<<detail<<'\n';
            std::cerr<<name<<": "<<detail<<'\n';
        }
        log.flush();
    }
    Check(count && list.eof(),"empty or unreadable effect list");
    std::cout<<"effects="<<count<<" failed="<<failed<<'\n';
    return failed?2:0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
