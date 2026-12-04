#include "test_departure_waypoints.h"
#include <cassert>
#include <chrono>
#include <fstream>
using namespace pal4::sdl_game;
int main(){
    const auto root=std::filesystem::temp_directory_path()/("pal4-departure-waypoints-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));
    struct Cleanup{std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
    for(const auto* name:{"m01_tomb","m01_exit","q01_house","q01_tree_n02","q01_tree_q01"})
        std::ofstream(root/(std::string(name)+".txt"))<<"0 20\n0 40\n";
    TestChapterDepartureWaypoints driver(root);
    assert(driver.Sample(StoryRoute::none,"M01","1",0,0,0).input.y==0);
    auto sample=driver.Sample(StoryRoute::m01_tomb,"M01","1",0,0,0);
    assert(sample.segment=="m01_tomb" && sample.input.y==1 && sample.waypoint==0);
    sample=driver.Sample(StoryRoute::m01_tomb,"M01","1",0,20,0);assert(sample.waypoint==1);
    driver.Sample(StoryRoute::none,"M01","1",0,20,0);
    sample=driver.Sample(StoryRoute::m01_tomb,"M01","1",0,20,0);assert(sample.waypoint==1);
    sample=driver.Sample(StoryRoute::m01_tomb,"M01","1",0,40,0);assert(sample.input.y==0);
    for(unsigned i=0;i<120;++i)sample=driver.Sample(StoryRoute::m01_tomb,"M01","1",0,40,0);
    assert(sample.boundary=="departure_trigger_not_observed:m01_tomb");
    assert(driver.Sample(StoryRoute::m01_exit,"M01","1",0,0,0).boundary=="departure_route_scene_mismatch");
    assert(driver.Sample(StoryRoute::m01_exit,"M01","3",0,0,0).segment=="m01_exit");
    assert(driver.Sample(StoryRoute::q01_tree,"Q01","N02",0,0,0).segment=="q01_tree_n02");
    assert(driver.Sample(StoryRoute::q01_tree,"Q01","Q01",0,0,0).segment=="q01_tree_q01");
    using Basis=std::pair<std::array<float,3>,std::array<float,3>>;
    TestChapterDepartureWaypoints modern(root);
    const Basis straight{{1,0,0},{0,0,1}},turned{{0,0,1},{-1,0,0}};
    auto a=modern.Sample(StoryRoute::q01_tree,"Q01","N02",0,0,90,straight);
    assert(a.input.x==0 && a.input.y==1 && a.waypoint==0);
    auto b=modern.Sample(StoryRoute::q01_tree,"Q01","N02",0,0,90,turned);
    assert(b.input.x==-1 && b.input.y==0 && b.waypoint==0);
    b=modern.Sample(StoryRoute::q01_tree,"Q01","N02",0,20,90,turned);
    assert(b.waypoint==1 && b.input.x==-1 && b.input.y==0);
    bool rejected=false;try{modern.Sample(StoryRoute::q01_tree,"Q01","N02",0,20,0,Basis{{1,0,0},{2,0,0}});}
    catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
