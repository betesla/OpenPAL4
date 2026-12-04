#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_model_binding.h"
#include "core/effects/render_backend.h"
#include "core/effects/scene_render_queue.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
// The view comes from an actual active original Combat model.
void TestCombatActorAlphaQueueGpu(RenderBackend& backend,CombatCameraProvider& camera,
    const CombatBoundModelView& view,const std::filesystem::path& output){
    auto& device=backend.device();std::string error;
    if(!camera.Active() || !device.resourceChangesAllowed() || !device.setCamera(camera.RenderPose(800.f/600.f),error))
        throw std::logic_error("Combat alpha fixture requires an idle active camera: "+error);
    if(!device.setAmbientLight({1.f,1.f,1.f,1.f},error))throw std::runtime_error("Combat original world ambient light: "+error);
    auto actor=backend.createActor();if(!actor)throw std::logic_error("Combat alpha fixture renderer absent");
    actor->Build(view.actor);std::vector<Matrix> pose;view.playback.SampleFrames(pose);
    actor->SetFrames(pose);actor->SetInstanceMatrix(view.instance_transform);
    SceneRenderQueue queue;ActorRenderOptions options;options.alpha_queue=&queue;
    std::size_t queued{},drawn{};
    options.submission_observer=[&](const SceneSubmission& event){
        if(event.stage==SceneSubmissionStage::queued)++queued;
        if(event.stage==SceneSubmissionStage::drawn)++drawn;
    };
    const auto capture=[&](bool change_after_submit){
        actor->SetMaterialColor(0x80ffffffu);actor->RefreshAlphaBindings();
        const auto bounds=actor->CalculateResourceBounds();
        if(!device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
        struct Frame{RenderDevice& device;std::string& error;bool active{true};~Frame(){if(active)(void)device.endFrame(error);}} frame{device,error};
        const auto screen=device.projectCameraScreen(view.position);
        std::cout<<"Combat alpha input position="<<view.position[0]<<','<<view.position[1]<<','<<view.position[2]
                 <<" screen="<<screen[0]<<','<<screen[1]<<" sphere="<<bounds.spheres[1][0]<<','<<bounds.spheres[1][1]<<','
                 <<bounds.spheres[1][2]<<','<<bounds.spheres[1][3]<<'\n';
        actor->Render({},options);
        if(queue.Empty())throw std::logic_error("original Combat actor submitted no alpha queue entries");
        if(change_after_submit)actor->SetMaterialColor(0u);
        queue.Flush();std::vector<std::uint8_t> pixels;
        if(!device.captureRgba(pixels,error) || !device.endFrame(error))throw std::runtime_error(error);
        frame.active=false;if(!device.present(error))throw std::runtime_error(error);queue.Clear();return pixels;
    };
    const auto before=capture(false),frozen=capture(true);
    actor->SetMaterialColor(0u);actor->RefreshAlphaBindings();
    if(!device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
    struct Frame{RenderDevice& device;std::string& error;bool active{true};~Frame(){if(active)(void)device.endFrame(error);}} frame{device,error};
    actor->Render({},options);queue.Flush();std::vector<std::uint8_t> faded;
    if(!device.captureRgba(faded,error) || !device.endFrame(error))throw std::runtime_error(error);
    frame.active=false;if(!device.present(error))throw std::runtime_error(error);queue.Clear();
    if(before.size()!=faded.size() || before.size()!=frozen.size() || before.size()!=800u*600u*4u)
        throw std::logic_error("Combat alpha fixture capture size");
    std::filesystem::create_directories(output);
    auto save=[&](const char* name,const std::vector<std::uint8_t>& image,bool difference){
        std::ofstream file(output/name,std::ios::binary);if(!file)throw std::runtime_error("Combat alpha evidence file");file<<"P6\n800 600\n255\n";
        for(std::size_t i=0;i<image.size();i+=4u)for(std::size_t c=0;c<3u;++c){
            const auto v=difference?static_cast<unsigned char>(std::abs(int(image[i+c])-int(before[i+c]))):image[i+c];file.put(static_cast<char>(v));
        }
        if(!file)throw std::runtime_error("Combat alpha evidence write");
    };
    save("combat-alpha-submitted.ppm",before,false);save("combat-alpha-frozen.ppm",frozen,false);
    save("combat-alpha-frozen-diff.ppm",frozen,true);save("combat-alpha-faded.ppm",faded,false);save("combat-alpha-diff.ppm",faded,true);
    std::size_t changed{};for(std::size_t i=0;i<before.size();i+=4u)changed+=before[i]!=faded[i] || before[i+1u]!=faded[i+1u] || before[i+2u]!=faded[i+2u];
    std::cout<<"Combat alpha queue GPU: changed_pixels="<<changed<<'\n';
    std::cout<<"Combat alpha submissions queued="<<queued<<" drawn="<<drawn<<'\n';
    if(before!=frozen)throw std::logic_error("deferred Combat actor changed after material mutation");
    if(!changed)throw std::logic_error("next Combat frame did not consume changed material");
}
}
