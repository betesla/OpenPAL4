#include "ray_geometry.h"
#include <iostream>
#include <limits>

using namespace pal4::vulkan::ray;
namespace {
struct Vertex {float position[3];};
struct Draw {unsigned first,count;};
struct Scene {std::vector<Vertex> vertices;std::vector<Draw> draws;};
struct Appearance {bool visible{true};float color[4]{1,1,1,1};};
void check(bool b){if(!b)throw std::runtime_error("ray geometry contract");}
template<class F>void reject(F fn){
    try{fn();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("invalid ray geometry accepted");
}
}
int main()try{
    Scene s;
    for(unsigned i=0;i<9;++i)s.vertices.push_back({{float(i),float(i%3),float(i%2)}});
    s.draws={{6,3},{0,3},{3,3}};
    const std::array<bool,3> alpha{false,true,false};
    Geometry g;g.capture(s,alpha,2);
    check(g.points.size()==6 && g.points[0][0]==6 && g.points[3][0]==3);
    check(g.solid.size()==2 && g.solid[1]==2);
    std::array<Appearance,3> appearance{};
    appearance[1].visible=false;check(g.compatible(appearance));
    appearance[0].color[3]=.5f;check(!g.compatible(appearance));
    appearance[0].color[3]=1;appearance[2].visible=false;check(!g.compatible(appearance));
    reject([&]{Geometry{}.capture(s,alpha,1);});
    reject([&]{Geometry{}.capture(s,std::array<bool,3>{true,true,true},2);});
    s.draws[2].count=2;
    reject([&]{Geometry{}.capture(s,alpha,9);});
    s.draws[2]={8,3};
    reject([&]{Geometry{}.capture(s,alpha,9);});
    s.draws[2]={0,3};s.vertices[0].position[2]=std::numeric_limits<float>::infinity();
    reject([&]{Geometry{}.capture(s,alpha,9);});
    check(aligned(257,256)==512 && aligned(512,256)==512);
    reject([]{aligned(UINT64_MAX,256);});
    reject([]{aligned(15,3);});
    check(fits(MiB,0,0,16*MiB,3*MiB,MiB));
    check(!fits(MiB,0,0,16*MiB,3*MiB,MiB+1));
    check(!fits(1,deviceLimit,0,16*MiB,0,0));
    check(!fits(1,2*MiB,2*MiB,16*MiB,0,0));
    check(!fits(UINT64_MAX,0,0,UINT64_MAX,0,0));
    Lifetime life;check(life.includeBuild());
    check(!life.complete() && life.includeBuild()); // discarded before successful submit
    life.accept();check(!life.includeBuild() && life.building);
    check(life.complete() && !life.complete());
    life.accept();check(!life.building && !life.includeBuild());
    std::cout<<"PASS static world geometry, visibility, budgets, scratch and slot reuse\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
