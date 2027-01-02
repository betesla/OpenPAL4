#include "story_trial.h"

#include <stdexcept>
#ifdef PAL4_TEST_STORY_CAMERAS
#include "core/scene/camera_tracks.h"
#include "core/resources/package.h"
#include <fstream>
#endif

namespace {
using namespace pal4::switch_game::bench;
void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}

void Routes(){
    static_assert(IsStoryTrial("q03","xn04Y") && IsStoryTrial("Q06","q06jh") &&
                  IsStoryTrial("q09","Q09Y") && IsStoryTrial("Q12","Q12") && IsStoryTrial("M01","2"));
    static_assert(!IsStoryTrial("Q09","Q09") && !IsStoryTrial("M01","02") &&
                  !IsStoryTrial("Q03","XN04") && !IsStoryTrial("Q03","Q03XY") &&
                  !IsStoryTrial("M01",std::string_view("2\0",2)));
    for(const auto& route:story_detail::routes){
        Check(story_detail::Find(route.world,route.logical)==&route,"ambiguous story key");
        Check(story_detail::NeedsCameraEntry(route,60901,true,1)==(route.id==135),
              "camera-only entry must be confined to Q06JH");
        Check(!story_detail::NeedsCameraEntry(route,141800,true,1) &&
              !story_detail::NeedsCameraEntry(route,60901,false,1) &&
              !story_detail::NeedsCameraEntry(route,60901,true,2) &&
              !story_detail::NeedsCameraEntry(route,60901,true,0),
              "active, nested or uninitialized scripts may not receive an extra arena entry");
        story_detail::Playback playback;
        unsigned calls{};
        auto start=[&](std::string_view name){
            Check(name==route.takes[calls%route.takes.size()],"incorrect order");
            ++calls;
            return true;
        };
        for(unsigned n=0;n<10;++n){
            Check(playback.Pump(route,false,false,start),"failed to issue take");
            Check(playback.Pump(route,true,true,start) && playback.Pump(route,true,false,start) &&
                  playback.Pump(route,false,true,start),"busy take rejected");
            Check(calls==n+1 && playback.completed==n && playback.issued==n+1,"busy take replaced");
        }
        Check(!playback.Pump(route,false,false,[](auto){return false;}) &&
              playback.issued==10 && playback.completed==10,"missing take silently accepted");
    }
}

#ifdef PAL4_TEST_STORY_CAMERAS
// Optional desktop contract: link like camera_tracks_tests and pass the
// original scenedata.cpk. No device, renderer or saves are required.
void RealCameras(const char* path){
    using namespace pal4::portable;
    std::ifstream file(path,std::ios::binary);
    PackageReader package(file);
    for(const auto& route:story_detail::routes){
        GameCameraSystem cameras;
        cameras.SetCollision(false);
        CameraTracks tracks(cameras,[&](std::string_view member){return package.ReadIfPresent(member);});
        Check(std::get<std::int32_t>(tracks.Prepare(route.world,route.logical,route.file).value)==1,
              "real camera missing");
        story_detail::Playback playback;
        auto previous=cameras.Pose();
        unsigned changed{};
        for(unsigned frame=0;frame<10000;++frame){
            Check(playback.Pump(route,tracks.Playing(),tracks.Waiting(),[&](std::string_view take){
                auto result=tracks.RunSingle({},take,false);
                return !result.suspend && std::get<std::int32_t>(result.value)==1 && tracks.Playing() && tracks.Waiting();
            }),"real take missing or not started");
            Check(tracks.Advance(.05f).empty(),"orphaned script completion");
            cameras.Update(0,{});
            const auto pose=cameras.Pose();
            if(previous.eye!=pose.eye || previous.forward!=pose.forward)++changed;
            previous=pose;
            if(playback.issued==8 && !tracks.Playing() && !tracks.Waiting())break;
        }
        Check(playback.issued==8 && !tracks.Playing() && !tracks.Waiting() &&
              cameras.TracksBound() && changed>1,"two real camera loops not observed");
    }
}
#endif
}
int main(int argc,char** argv){
    Routes();
#ifdef PAL4_TEST_STORY_CAMERAS
    Check(argc==2,"expected scenedata.cpk path");
    RealCameras(argv[1]);
#else
    (void)argc;(void)argv;
#endif
}
