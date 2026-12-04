#include "../../app/sdl/audio_bindings.h"
#include "core/effects/effect_document.h"
#include "core/effects/effect_playback.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include "media/audio/effect_audio.h"
#include "media/audio/sound.h"
#include "media/audio/sound_asset.h"
#include "media/audio/openal_sound_3d.h"
#include "core/session/game_session.h"
#include "core/effects/effect_nested.h"
#include "core/effects/effect_sequence_anim.h"
#include "core/effects/effect_group_renderer.h"
#include "core/objects/game_camera.h"
#ifdef PAL4_STUNT_EFFECT_HOST
#include "../../../tools/portable/librw_host_probe/native_host_fixture.h"
#else
#include "render/librw/librw_backend.h"
#endif
#include "../../media/audio/audio.h"
#include "../../app/combat/battle_audio.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <algorithm>
using namespace pal4::portable;
struct Next final:IScriptContextServices {
    ScriptResponse Invoke(const ScriptRequest&)override{throw std::logic_error("unexpected script sound service");}
};
struct Random final : ParticleRandom {
    std::mt19937 engine;
    unsigned Time() override { return 1234; }
    void Seed(unsigned seed) override { engine.seed(seed); }
    int Next15() override { return static_cast<int>(engine() & 32767); }
};
struct VisualCapture {
    std::unique_ptr<EffectRenderer> renderer;std::vector<std::uint8_t> first,last;
    unsigned first_frame{},last_frame{},max_triangles{};std::size_t max_pixels{};
};
void WritePpm(const std::filesystem::path& path,const std::vector<std::uint8_t>& pixels,unsigned width,unsigned height){
    std::ofstream out(path,std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";
    for(std::size_t i=0;i<pixels.size();i+=4)out.write(reinterpret_cast<const char*>(pixels.data()+i),3);
    if(!out)throw std::runtime_error("cannot write GPU capture");
}
void CaptureVisual(RenderBackend& backend,const EffectPlayback& playback,const RenderCamera& camera,
                   std::string_view target,VisualCapture& capture,unsigned frame){
    auto& device=backend.device();std::string error;
    if(!device.setCamera(camera,error)||!device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
    unsigned triangles{};
    std::function<void(const EffectDialog&)> visit=[&](const EffectDialog& dialog){
        const auto& seq=dialog.Sequence();
        for(std::size_t i=0;i<seq.ObjectCount();++i){
            if(const auto* nested=seq.Nested(i)){if(const auto* child=nested->Child())visit(*child);continue;}
            if(seq.ObjectName(i)!=target||!dialog.Queued(i)||!dialog.RenderAllowed(i,camera.eye))continue;
            if(const auto* anim=seq.SequenceAnim(i)){
                if(!anim->Visible())continue;
                if(!capture.renderer){capture.renderer=backend.createEffect();capture.renderer->Build(anim->Mesh().textures);}
                triangles+=capture.renderer->Render(anim->Mesh().vertices,anim->Mesh().draws,anim->Transform(),anim->RenderState(),anim->Appearance());
            }else if(const auto* particle=seq.Particle(i)){
                if(!particle->Visible()||!particle->IsCollection())continue;
                const auto& mesh=particle->CollectionTemplate().Mesh();
                if(!capture.renderer){capture.renderer=backend.createEffect();capture.renderer->Build(mesh.textures);}
                for(const auto* visual:particle->CollectionVisuals()){
                    const auto color=visual->CollectionColor();if(!color[3])continue;std::array<float,4> rgba{};
                    for(unsigned c=0;c<4;++c)rgba[c]=float(color[c])/255.f;
                    const std::array<DrawAppearance,1> appearance{{{true,rgba}}};
                    triangles+=capture.renderer->Render(mesh.vertices,mesh.draws,visual->Transform(),visual->RenderState(),appearance);
                }
            }
        }
    };
    playback.Visit([&](unsigned,const EffectDialog& dialog){visit(dialog);});
    std::vector<std::uint8_t> pixels;
    if(!device.captureRgba(pixels,error)||!device.endFrame(error)||!device.present(error))throw std::runtime_error(error);
    std::size_t changed{};for(std::size_t i=0;i<pixels.size();i+=4)if(pixels[i]||pixels[i+1]||pixels[i+2])++changed;
    capture.max_pixels=std::max(capture.max_pixels,changed);capture.max_triangles=std::max(capture.max_triangles,triangles);
    if(changed){if(capture.first.empty()){capture.first=pixels;capture.first_frame=frame;}else if(capture.first!=pixels){capture.last=std::move(pixels);capture.last_frame=frame;}}
}
int main(int argc,char** argv)try{
    if(argc<2 || argc>4 || (argc==3 && std::string_view(argv[2])!="--diagnostic") || (argc==4 && std::string_view(argv[2])!="--render" && std::string_view(argv[2])!="--effect"))throw std::invalid_argument("usage: probe GAME_DATA [--diagnostic | --render OUTPUT_DIR | --effect NAME]");
    const bool diagnostic=argc==3,render=argc==4 && std::string_view(argv[2])=="--render",generic=argc==4 && std::string_view(argv[2])=="--effect";
    const std::string effect_name=generic?argv[3]:"H_401_X01_1";
    std::ifstream input(ResolveOriginalPath(std::filesystem::path(argv[1])/"effect.cpk"),std::ios::binary);
    if(!input)throw std::runtime_error("original effect package is unavailable");
    PackageReader package(input);
    EffectDocuments documents([&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);});
    const auto document=documents.Load(effect_name);const auto plan=ReadEffectPlan(*document);
    std::cout<<"objects="<<plan.object_ids.size()<<" tasks="<<plan.task_ids.size()<<'\n';
    for(const auto id:plan.task_ids)std::cout<<"task="<<id<<'\n';
    EffectTextures textures([&](std::string_view name)->std::optional<std::vector<std::uint8_t>>{if(!package.Find(name))return {};return package.Read(name);});
    Random random;ParticleCounts particles;EffectObjectCounts objects;
    const std::filesystem::path game_data=argv[1];Next next;
    ChapterHost host;
    host.sound_services=std::make_unique<SoundServices>(next,1,[&](std::string_view name){return ReadOriginalSound(game_data,name);});
    pal4::sdl_game::Audio samples(pal4::sdl_game::MakeAudioBindings(host));
    pal4::sdl_game::ChapterCombatAudio spatial(game_data,1,OpenAlDistanceModel::inverse_clamped);
    EffectAudio audio(*host.sound_services,&spatial.Spatial());
    EffectPlayback playback([&](std::string_view name){return ReadEffectPlan(*documents.Load(name));},textures,random,particles,objects,&audio);
    GameCameraSystem cameras;cameras.SetParameters(0,{0,0,0},{0,0,0},100.f);
    const auto camera=cameras.RenderPose(4.f/3.f);const auto view=cameras.Matrix(4.f/3.f);
    playback.SetSceneCamera(camera);
#ifdef PAL4_STUNT_EFFECT_HOST
    std::unique_ptr<pal4::graphics::test::Host> gl_host;
#endif
    std::unique_ptr<RenderBackend> backend;std::unique_ptr<EffectGroupRenderer> group_renderer;VisualCapture xlz,lz5;std::filesystem::path output;
    std::vector<std::uint8_t> combined;std::size_t combined_pixels{};unsigned combined_triangles{};bool queue_cleared{};
    if(render){output=argv[3];if(!std::filesystem::create_directory(output))throw std::runtime_error("GPU output directory must be new");std::string error;
#ifdef PAL4_STUNT_EFFECT_HOST
        gl_host=std::make_unique<pal4::graphics::test::Host>(true);
        backend=pal4::graphics::CreateLibrwHostBackend(pal4::graphics::test::Descriptor(*gl_host),error,{false});
#else
        backend=pal4::graphics::CreateOffscreenLibrwBackend(error,{false});
#endif
        if(!backend)throw std::runtime_error(error);
        group_renderer=std::make_unique<EffectGroupRenderer>(*backend);}
    unsigned messages=0,finishes=0,frame=0;EffectPlayback::Handle effect{};
    playback.BindMessageListener(&messages,[&](auto h,std::string_view message){if(h.id!=effect.id||h.system!=effect.system||(!generic&&(message!="ATK"||messages)))throw std::runtime_error("unexpected effect message or handle");std::cerr<<"frame="<<frame<<" message="<<message<<'\n';++messages;});
    playback.BindFinishListener(&finishes,[&](auto h,std::int32_t){if(h.id!=effect.id||h.system!=effect.system||finishes)throw std::runtime_error("unexpected effect finish handle");std::cerr<<"frame="<<frame<<" finish\n";++finishes;});
    const auto issue=playback.SupportIssue(effect_name);
    if(!issue.empty())throw std::runtime_error("unsupported effect: "+issue);
    effect=playback.CreateUnpausedAt(effect_name,{0,0,0},1,false);
    if(!playback.Contains(effect))throw std::runtime_error("effect creation failed");
    if(!playback.BeginWaiting(effect))throw std::runtime_error("effect task activation failed");
    for(;frame<(generic?1800u:300u) && playback.Contains(effect);++frame){
        playback.Advance(1.f/60.f);
        spatial.Pump();
        while(auto command=host.sound_services->TakeCommand()){
            if(command->kind==SoundCommandKind::play){std::cerr<<"frame="<<frame<<" sound="<<command->member<<'\n';samples.PlaySound(*command);}
            else samples.StopSound(command->handle);
        }
        samples.Poll();
        if(render && playback.Contains(effect)){
            group_renderer->Prepare(playback,view,camera.eye);
            if(!queue_cleared && group_renderer->QueuedCount()){group_renderer->ClearQueued();if(group_renderer->QueuedCount())throw std::logic_error("effect geometry queue failed to clear");group_renderer->Prepare(playback,view,camera.eye);queue_cleared=true;}
            auto& device=backend->device();std::string error;if(!device.setCamera(camera,error)||!device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
            const auto triangles=group_renderer->Draw();if(group_renderer->QueuedCount())throw std::logic_error("effect geometry queue not consumed");
            std::vector<std::uint8_t> pixels;if(!device.captureRgba(pixels,error)||!device.endFrame(error)||!device.present(error))throw std::runtime_error(error);
            std::size_t changed{};for(std::size_t i=0;i<pixels.size();i+=4)if(pixels[i]||pixels[i+1]||pixels[i+2])++changed;
            if(changed>combined_pixels){combined_pixels=changed;combined_triangles=triangles;combined=std::move(pixels);}
            CaptureVisual(*backend,playback,camera,"xlz",xlz,frame);CaptureVisual(*backend,playback,camera,"lz5",lz5,frame);
        }
        if(diagnostic&&(frame==0||frame==30||frame==120||frame==299)){std::cerr<<"frame="<<frame<<" state=";playback.WriteReport(std::cerr,false);std::cerr<<'\n';}
    }
    if((!generic&&messages!=1) || finishes!=1 || playback.Contains(effect)){std::cerr<<"failure state=";playback.WriteReport(std::cerr,false);std::cerr<<'\n';throw std::runtime_error("effect did not finish with expected messages");}
    if(render){const auto info=backend->device().info();if(!queue_cleared||!combined_pixels||!combined_triangles)throw std::runtime_error("combined effect geometry queue produced no pixels");WritePpm(output/"combined.ppm",combined,info.width,info.height);std::cout<<"combined triangles="<<combined_triangles<<" pixels="<<combined_pixels<<'\n';for(auto item:{std::pair{"xlz",&xlz},std::pair{"lz5",&lz5}}){auto& c=*item.second;if(c.first.empty()||c.last.empty()||!c.max_triangles||!c.max_pixels)throw std::runtime_error(std::string(item.first)+" GPU capture missing or unchanged");auto diff=c.first;for(std::size_t i=0;i<diff.size();i+=4){for(unsigned k=0;k<3;++k)diff[i+k]=static_cast<std::uint8_t>(std::abs(int(c.first[i+k])-int(c.last[i+k])));diff[i+3]=255;}WritePpm(output/(std::string(item.first)+"-first.ppm"),c.first,info.width,info.height);WritePpm(output/(std::string(item.first)+"-last.ppm"),c.last,info.width,info.height);WritePpm(output/(std::string(item.first)+"-diff.ppm"),diff,info.width,info.height);std::cout<<item.first<<" first="<<c.first_frame<<" last="<<c.last_frame<<" max_triangles="<<c.max_triangles<<" max_pixels="<<c.max_pixels<<'\n';}}
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
