#pragma once
#include "test_story_inputs.h"
#include "../../app/sdl/mainline_waypoint_input.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>

namespace pal4::sdl_game {
struct DepartureWaypointSample {
    graphics::test::MainlineInput input{};
    std::string segment, boundary;
    std::size_t waypoint{};
};
// Diagnostic steering only; each segment is selected by the live world/scene.
// Releasing movement for a dialog must not reset that segment's progress.
class TestChapterDepartureWaypoints {
    struct Segment {
        graphics::test::MainlineWaypointInput points;
        unsigned frames{}, exhausted{};
        explicit Segment(std::istream& input):points(input){}
    };
    std::filesystem::path directory_;
    std::map<std::string,std::unique_ptr<Segment>> segments_;
public:
    explicit TestChapterDepartureWaypoints(std::filesystem::path directory):directory_(std::move(directory)){}
    DepartureWaypointSample Sample(StoryRoute route,const std::string& world,const std::string& area,
                                    float x,float z,float yaw,
                                    const std::optional<std::pair<std::array<float,3>,std::array<float,3>>>& camera={}){
        DepartureWaypointSample result;
        if(route==StoryRoute::none)return result;
        if(route==StoryRoute::m01_tomb && world=="M01" && area=="1")result.segment="m01_tomb";
        else if(route==StoryRoute::m01_exit && world=="M01" && area=="3")result.segment="m01_exit";
        else if(route==StoryRoute::q01_house && world=="Q01" && area=="Q01")result.segment="q01_house";
        else if(route==StoryRoute::q01_tree && world=="Q01" && area=="N02")result.segment="q01_tree_n02";
        else if(route==StoryRoute::q01_tree && world=="Q01" && area=="Q01")result.segment="q01_tree_q01";
        else {result.boundary="departure_route_scene_mismatch";return result;}
        if(directory_.empty()){result.boundary="departure_waypoints_not_configured";return result;}
        auto& owner=segments_[result.segment];
        if(!owner){
            std::ifstream input(directory_/(result.segment+".txt"));
            if(!input){result.boundary="departure_waypoint_file_missing:"+result.segment;return result;}
            owner=std::make_unique<Segment>(input);
        }
        result.input=camera?owner->points.SampleCamera(x,z,camera->first,camera->second):owner->points.Sample(x,z,yaw);result.waypoint=owner->points.Next();
        if(++owner->frames>12000u)result.boundary="departure_waypoint_budget_reached:"+result.segment;
        if(owner->points.Finished() && ++owner->exhausted>120u)
            result.boundary="departure_trigger_not_observed:"+result.segment;
        return result;
    }
};
}
