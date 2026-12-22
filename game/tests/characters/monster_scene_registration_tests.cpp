#include "core/characters/monster_scene_registration.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
static void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
static Matrix Identity(){return {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};}
static unsigned Shapes(SceneCollision& c){std::ostringstream out;c.WriteReport(out);return out.str().find("\"shapes\":0")!=std::string::npos?0u:1u;}
int main(){try{
    unsigned events{};bool try_nested{},nested_rejected{};MonsterSceneRegistration* live=nullptr;
    SceneCollision collision([&](auto callback,bool entering,auto){Check(callback==0x106d4,"wrong callback");if(entering)++events;if(try_nested){try{live->Sync();}catch(const std::exception&){nested_rejected=true;}}});
    ObjectCollisionGeometry geometry;geometry.atomics.resize(1);
    geometry.atomics[0].triangles={{{Point3{-100,-100,0},Point3{100,-100,0},Point3{-100,100,0}}},{{Point3{100,-100,0},Point3{100,100,0},Point3{-100,100,0}}}};
    auto matrix=Identity(),frame=Identity();bool eligible=true;
    MonsterSceneRegistration registration(collision,geometry,0x10000,[&]{return std::vector<Matrix>{frame};},[&]{return matrix;},[&](auto i){Check(i==0,"wrong atomic");return eligible;});
    live=&registration;
    registration.Register();Check(registration.Registered() && Shapes(collision),"registration missing");
    auto upper=std::array<float,4>{0,2,-2,1},lower=std::array<float,4>{0,0,-2,1};Point3 delta{0,0,1.5};
    collision.Resolve(upper,lower,delta);Check(events==1,"contact not dispatched");
    registration.Sync();eligible=false;delta={0,0,1.5};collision.Resolve(upper,lower,delta);Check(events==1,"unchanged geometry ignored live eligibility");
    eligible=true;registration.Sync();try_nested=true;delta={0,0,1.5};collision.Resolve(upper,lower,delta);try_nested=false;Check(nested_rejected,"unchanged geometry bypassed resolving guard");
    const auto prior_events=events;matrix[14]=50;registration.Sync();delta={0,0,1.5};collision.Resolve(upper,lower,delta);Check(events==prior_events,"stale geometry");
    frame[14]=-50;registration.Sync();registration.Sync();
    delta={0,0,1.5};collision.Resolve(upper,lower,delta);
    Check(events==prior_events+1,"frame-only pose change was skipped");
    frame[14]=10;registration.Sync();
    frame[14]=-50;frame[0]=-1;frame[5]=-1;registration.Sync();
    frame[14]=90; // Live data may change before a published pose is used.
    auto frozen=collision.SnapshotForDiagnostic();
    delta={0,0,1.5};collision.Resolve(upper,lower,delta);
    Check(events==prior_events+2,"latest published reflected pose was not used");
    registration.Unregister();Check(!registration.Registered() && !Shapes(collision),"unregister failed");
    delta={0,0,1.5};frozen->Resolve(upper,lower,delta);
    unsigned builds{};
    const auto& mesh=geometry.atomics[0].triangles;
    CollisionObjectProperties props;props.owner=0x10000;props.callback=0x106d4;props.plugin=true;
    const auto shape=collision.Add(CollisionGroup::object,mesh,props);
    auto build=[&]{++builds;return mesh;};
    const auto box=LocalCollisionBounds(geometry.atomics[0]);
    collision.ReplaceDeferred(shape,box,build);
    auto far_upper=upper,far_lower=lower;far_upper[0]=far_lower[0]=1000;
    delta={0,0,1.5};collision.Resolve(far_upper,far_lower,delta);
    Check(!builds,"distant query rebuilt the mesh");
    for(unsigned i=0;i<2;++i){delta={0,0,1.5};collision.Resolve(upper,lower,delta);}
    Check(builds==1,"mesh was not materialized exactly once");
    collision.ReplaceDeferred(shape,box,build);
    collision.Replace(shape,mesh);
    delta={0,0,1.5};collision.Resolve(upper,lower,delta);
    Check(builds==1,"eager replacement did not discard pending update");
    collision.Remove(shape);
    geometry.atomics[0].frame=5;bool rejected=false;try{registration.Register();}catch(const std::exception&){rejected=true;}
    Check(rejected && !registration.Registered() && !Shapes(collision),"registration rollback failed");
    std::cout<<"monster collision registration, callback, transform and rollback passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
