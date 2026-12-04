#include "core/characters/active_character_fade.h"
#include "core/characters/monster_scene_registration.h"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <sstream>
using namespace pal4::portable;
static void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){try{
    const Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    Actor actor;actor.frames={{-1,identity}};actor.atomic_spheres={{0,{0,0,0,1}}};actor.mesh.draws.resize(1);
    auto& b=actor.render_bindings.emplace();b.materials={{255,255,255,255}};b.geometry_materials={{0}};b.geometry_flags={8};b.atomics={{0,4}};b.draws={{0,0}};
    DistanceOptimization engine;engine.SetEnabled(false);AtomicDistanceInstance material(actor,engine);
    auto legacy=actor;legacy.render_bindings->geometry_flags.clear();AtomicDistanceInstance legacy_material(legacy,engine);
    ActiveCharacterFade rejected_fade;bool rejected=false;
    try{(void)rejected_fade.Enqueue("legacy",legacy_material,[]{});}catch(const std::logic_error&){rejected=true;}
    Check(rejected && rejected_fade.Size()==0,"legacy fade accepted before state mutation");
    SceneCollision collision([](auto,auto,auto){});ObjectCollisionGeometry geometry;geometry.atomics.resize(1);
    CollisionTriangle triangle;triangle.points={Point3{0,0,0},Point3{1,0,0},Point3{0,1,0}};
    geometry.atomics[0].triangles.push_back(triangle);
    MonsterSceneRegistration registration(collision,geometry,0x10000,[&]{return std::vector<Matrix>{identity};},[&]{return identity;},[](auto){return true;});
    registration.Register();
    {std::ostringstream report;collision.WriteReport(report);Check(report.str().find("\"shapes\":1")!=std::string::npos,"fixture must register a real shape");}
    ActiveCharacterFade fade;unsigned leaves=0;
    Check(fade.Enqueue("Monster",material,[&]{registration.Unregister();++leaves;}),"enqueue");
    Check(!fade.Enqueue("monster",material,[&]{++leaves;}),"case insensitive duplicate");
    fade.Advance(1.f);auto draw=material.Evaluate(std::vector<Matrix>{identity},identity,{0,0,0});
    Check(draw[0].visible && draw[0].color[0]>0.49f && draw[0].color[0]<0.51f && draw[0].color[3]==draw[0].color[0],"actual material fade");
    fade.Advance(1.f);Check(fade.Size()==1 && leaves==0,"strict boundary");
    fade.Advance(.01f);Check(fade.Size()==0 && leaves==1 && !registration.Registered(),"actual leave");
    {std::ostringstream report;collision.WriteReport(report);Check(report.str().find("\"shapes\":0")!=std::string::npos,"fade leave leaked collision shape");}
    draw=material.Evaluate(std::vector<Matrix>{identity},identity,{0,0,0});Check(draw[0].color[3]==0,"final material");
    Check(fade.Enqueue("retry",material,[&]{if(++leaves==2)throw std::runtime_error("retry");}),"retry enqueue");
    for(float invalid:{-1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
        bool rejected=false;try{fade.Advance(invalid);}catch(const std::invalid_argument&){rejected=true;}
        Check(rejected && fade.Size()==1,"invalid time changed owner");
    }
    bool failed=false;try{fade.Advance(2.1f);}catch(const std::runtime_error&){failed=true;}
    Check(failed && fade.Size()==1 && leaves==2,"failed leave must retain owner");
    fade.Advance(.01f);Check(fade.Size()==0 && leaves==3,"failed leave retry");
    engine.SetEnabled(true);AtomicDistanceInstance near_material(actor,engine);ActiveCharacterFade near_fade;
    (void)near_material.Evaluate(std::vector<Matrix>{identity},identity,{0,0,0});
    near_fade.Enqueue("near",near_material,[]{});near_fade.Advance(1.f);
    draw=near_material.Evaluate(std::vector<Matrix>{identity},identity,{0,0,0});
    Check(draw[0].color[3]>0.49f && draw[0].color[3]<0.51f,"enabled near rendering retains fade");
    auto far=identity;far[12]=1175;draw=near_material.Evaluate(std::vector<Matrix>{far},identity,{0,0,0});
    Check(draw[0].color[3]>0.49f && draw[0].color[3]<0.51f,"distance band writes material");
    near_fade.Advance(.5f);draw=near_material.Evaluate(std::vector<Matrix>{far},identity,{0,0,0});
    Check(draw[0].color[3]>0.49f && draw[0].color[3]<0.51f,"distance band overrides queue color");
    draw=near_material.Evaluate(std::vector<Matrix>{identity},identity,{0,0,0});Check(draw[0].color[3]==1,"distance recovery restores white");
    std::cout<<"active character fade material and strict removal passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
