#include "../../app/combat/actor_visual_events.h"
#include "chapter_ui_session.h"
#include "core/combat/system_owner.h"
#include "core/combat/stats_actors.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_monster_state_events.h"
#include "core/combat/combat_start_owner.h"
#include "core/effects/render_device.h"
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
// Caller supplies the live M01 roster, typed event producers, active Combat
// camera, original CEGUI session/imagesets and its actual coordinate transform.
void TestCombatActorVisualsGpu(ChapterCombatSystemOwner& system,CombatStartOwner& start,
    ChapterCombatStatsActors& stats,CombatMonsterStateEvents& monster_events,
    NativeScriptEventRouter& router,CombatCameraProvider& camera,RenderDevice& device,
    ChapterCombatActorVisualEvents& visuals,
    const std::filesystem::path& output){
    (void)system;(void)monster_events;(void)router;
    auto& roster=start.Roster();
    if(roster.Players().empty() || roster.Monsters().empty() || !camera.Active())
        throw std::logic_error("Combat visual GPU fixture requires live M01 actors and camera");
    const auto player=roster.Players().front().actor,monster=roster.MonsterActor(0);
    auto& target=start.Registry().Monster(monster);const auto hp=target.CurrentStat(7u);
    if(target.Id()!=2501 || hp<=1)throw std::logic_error("Combat visual GPU fixture requires live Monster 2501");
    std::filesystem::create_directories(output);
    std::string error;const auto info=device.info();
    if(info.width!=800 || info.height!=600 || !device.setCamera(camera.RenderPose(800.f/600.f),error))
        throw std::logic_error("Combat visual GPU fixture camera: "+error);
    struct Restore {ChapterCombatActorVisualEvents& visuals;CombatMonsterModel& actor;int hp;
        ~Restore(){try{actor.SetCurrentStat(7u,hp);visuals.Update(3.f);}catch(...){std::terminate();}}} restore{visuals,target,hp};
    auto capture=[&](ChapterCombatActorVisualEvents& visuals){
        if(!device.beginFrame({0,0,0,255},error))throw std::runtime_error(error);
        struct Frame {RenderDevice& device;std::string& error;bool active{true};~Frame(){if(active)(void)device.endFrame(error);}} frame{device,error};
        visuals.Render();std::vector<std::uint8_t> pixels;
        if(!device.captureRgba(pixels,error) || !device.endFrame(error))throw std::runtime_error(error);
        frame.active=false;if(!device.present(error))throw std::runtime_error(error);
        if(pixels.size()!=800u*600u*4u)throw std::logic_error("Combat visual capture size differs");
        return pixels;
    };
    auto save=[&](const char* name,const std::vector<std::uint8_t>& pixels,const std::vector<std::uint8_t>* baseline){
        std::ofstream file(output/name,std::ios::binary);if(!file)throw std::runtime_error("Combat visual evidence file");
        file<<"P6\n800 600\n255\n";
        for(std::size_t i=0;i<pixels.size();i+=4u)for(std::size_t c=0;c<3u;++c){
            const auto value=baseline?static_cast<unsigned char>(std::abs(int(pixels[i+c])-int((*baseline)[i+c]))):pixels[i+c];
            file.put(static_cast<char>(value));
        }
        if(!file)throw std::runtime_error("Combat visual evidence write");
    };
    const auto baseline=capture(visuals);
    target.SetCurrentStat(7u,hp-1);visuals.Update(.1f);const auto number=capture(visuals);
    visuals.Update(3.f);
    if(capture(visuals)!=baseline)throw std::logic_error("Combat number activity did not retire");
    (void)stats.DispatchActorEvent("ae_attack_missed",player,monster);
    visuals.Update(.1f);const auto miss=capture(visuals);
    if(number.size()!=baseline.size() || miss.size()!=baseline.size())
        throw std::logic_error("Combat original visual capture dimensions changed");
    auto differences=[&](const auto& image){std::size_t count{};
        for(std::size_t i=0;i<image.size();i+=4u)
            count+=image[i]!=baseline[i] || image[i+1u]!=baseline[i+1u] || image[i+2u]!=baseline[i+2u];
        return count;
    };
    const auto number_pixels=differences(number),miss_pixels=differences(miss);
    save("combat-actor-baseline.ppm",baseline,nullptr);save("combat-actor-number.ppm",number,nullptr);
    save("combat-actor-number-diff.ppm",number,&baseline);save("combat-actor-miss.ppm",miss,nullptr);
    save("combat-actor-miss-diff.ppm",miss,&baseline);
    std::cout<<"Combat actor visual GPU: number_pixels="<<number_pixels<<" miss_pixels="<<miss_pixels<<'\n';
    if(!number_pixels || !miss_pixels)
        throw std::logic_error("Combat original number or miss image did not alter GPU output");
    visuals.Update(3.f);
}
}
