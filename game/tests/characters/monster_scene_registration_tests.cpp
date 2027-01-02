#include "core/characters/monster_scene_registration.h"
#include "core/characters/monster_frame_profile.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
static void Check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
static Matrix Identity(){return {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};}
static unsigned Shapes(SceneCollision& c){std::ostringstream out;c.WriteReport(out);return out.str().find("\"shapes\":0")!=std::string::npos?0u:1u;}
int main(){try{
    const auto measure=[]{
        detail::MonsterTimer total(detail::MonsterMetric::motion);
        detail::MonsterTimer animation(detail::MonsterMetric::animation);
    };
    measure();Check(!profile::current.count,"inactive profiler recorded monster timings");
    for(int i=0;i<2;++i){
        profile::FrameScope scope;
        measure();measure();
        Check(profile::current.count==2 && !profile::current.dropped,"monster timers not aggregated per frame");
        Check(std::string_view(profile::current.events[0].name.data())=="monsters.motion.animation" &&
              std::string_view(profile::current.events[1].name.data())=="monsters.motion.total","monster timer labels");
    }
    unsigned events{};bool try_nested{},nested_rejected{};MonsterSceneRegistration* live=nullptr;
    SceneCollision collision([&](auto callback,bool entering,auto){Check(callback==0x106d4,"wrong callback");if(entering)++events;if(try_nested){try{live->Sync();}catch(const std::exception&){nested_rejected=true;}}});
    ObjectCollisionGeometry geometry;geometry.atomics.resize(1);
    geometry.atomics[0].triangles={{{Point3{-100,-100,0},Point3{100,-100,0},Point3{-100,100,0}}},{{Point3{100,-100,0},Point3{100,100,0},Point3{-100,100,0}}}};
    auto matrix=Identity(),frame=Identity();bool eligible=true;
    unsigned reused{};
    MonsterSceneRegistration registration(collision,geometry,0x10000,[&](std::vector<Matrix>& frames){
        if(frames.capacity())++reused;
        frames.assign(1,frame);
    },[&]{return matrix;},[&](auto i){Check(i==0,"wrong atomic");return eligible;});
    live=&registration;
    registration.Register();Check(registration.Registered() && Shapes(collision),"registration missing");
    auto upper=std::array<float,4>{0,2,-2,1},lower=std::array<float,4>{0,0,-2,1};Point3 delta{0,0,1.5};
    collision.Resolve(upper,lower,delta);Check(events==1,"contact not dispatched");
    registration.Sync();eligible=false;delta={0,0,1.5};collision.Resolve(upper,lower,delta);Check(events==1,"unchanged geometry ignored live eligibility");
    Check(reused==1,"registration did not recycle pose storage on sync");
    eligible=true;registration.Sync();try_nested=true;delta={0,0,1.5};collision.Resolve(upper,lower,delta);try_nested=false;Check(nested_rejected,"unchanged geometry bypassed resolving guard");
    const auto prior_events=events;matrix[14]=50;registration.Sync();delta={0,0,1.5};collision.Resolve(upper,lower,delta);Check(events==prior_events,"stale geometry");
    frame[14]=-50;registration.Sync();registration.Sync();
    delta={0,0,1.5};collision.Resolve(upper,lower,delta);
    Check(events==prior_events+1,"frame-only pose change was skipped");
    frame[14]=10;registration.Sync();
    frame[14]=-50;frame[0]=-1;frame[5]=-1;registration.Sync();
    frame[14]=90; // Live data may change before a published pose is used.
    matrix[15]=0;
    bool invalid=false;try{registration.Sync();}catch(const std::runtime_error&){invalid=true;}
    Check(invalid,"invalid replacement accepted");
    matrix[15]=1;
    auto frozen=collision.SnapshotForDiagnostic();
    delta={0,0,1.5};collision.Resolve(upper,lower,delta);
    Check(events==prior_events+2,"latest published reflected pose was not used");
    registration.Sync(); // unregister with an outstanding deferred mesh
    registration.Unregister();Check(!registration.Registered() && !Shapes(collision),"unregister failed");
    registration.Register();
    frame[14]=-50;registration.Sync();matrix[14]=500;
    delta={0,0,1.5};collision.Resolve(upper,lower,delta);
    Check(events==prior_events+3,"re-registration did not own its published pose");
    registration.Unregister();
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
    {
        std::vector<unsigned> order;
        std::vector<std::uint32_t> handles;
        for(unsigned i=0;i<40;++i){
            handles.push_back(collision.Add(CollisionGroup::object,mesh,props,[&,i]{order.push_back(i);return true;}));
            if(i==0)collision.ReplaceDeferred(handles.front(),box,build);
        }
        collision.Remove(handles[1]);
        const auto last=handles.back();
        for(auto invalid:{shape,handles[1],last+1u,last+0x100u,0u,0xfffffe00u}){
            bool invalid_rejected=false;
            try{collision.RequireReplaceable(invalid);}catch(const std::logic_error&){invalid_rejected=true;}
            Check(invalid_rejected,"removed or misaligned collision handle accepted");
        }
        auto copy=collision.SnapshotForDiagnostic();
        Check(order.size()==39 && order[0]==0 && order[1]==2 && order.back()==39 && builds==2,
              "snapshot skipped a live shape, visited a hole or lost deferred geometry on growth");
        std::ostringstream report;collision.WriteReport(report);
        Check(report.str().find("\"shapes\":39,")!=std::string::npos,"removed handles counted as live shapes");
        for(unsigned i=0;i<handles.size();++i)if(i!=1)collision.Remove(handles[i]);
        Check(!Shapes(collision) && Shapes(*copy),"snapshot did not own the live registrations");
    }
    {
        // The first plane remains finite when scaled in Z. The second
        // overflows. Both have unmaterialized builders from the prior sync.
        auto group=geometry;
        group.atomics.push_back(geometry.atomics.front());
        for(auto& tri:group.atomics[1].triangles)for(auto& p:tri.points)p[2]=100;
        auto transform=Identity();
        unsigned contacts{};SceneCollision c([&](auto,bool entering,auto){if(entering)++contacts;});
        MonsterSceneRegistration reg(c,group,0x10000,[&]{return std::vector<Matrix>{transform};},
                                     []{return Identity();},[](auto){return true;});
        reg.Register();
        transform[14]=50;reg.Sync();
        transform[14]=0;transform[10]=1.e37f;
        bool failed=false;
        try{reg.Sync();}catch(const std::runtime_error&){failed=true;}
        Check(failed,"second atomic overflow did not reject registration update");
        // If the rejected tail borrowed the new pose this would throw.
        (void)c.SnapshotForDiagnostic();
        std::array<float,4> top{0,2,-2,1},bottom{0,0,-2,1};
        Point3 shift{0,0,1.5};
        c.Resolve(top,bottom,shift);
        Check(contacts==1,"accepted prefix lost its newly installed pose");
        transform=Identity();reg.Sync();reg.Sync();
        (void)c.SnapshotForDiagnostic();
        reg.Unregister();
    }
    geometry.atomics[0].frame=5;bool rejected=false;try{registration.Register();}catch(const std::exception&){rejected=true;}
    Check(rejected && !registration.Registered() && !Shapes(collision),"registration rollback failed");
    std::cout<<"monster collision registration, callback, transform and rollback passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
