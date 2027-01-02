#include "../../render/vulkan/atomic_clip_visibility.h"
#include "../../render/vulkan/rigid_effect_bounds.h"
#include "../../render/vulkan/effect_pixel_center.h"
#include "core/base/actor_submission_profile.h"
#include <sstream>
#include <limits>
#include <cstdlib>
#include <random>
#define CHECK(x) do {if(!(x)) return EXIT_FAILURE;} while(false)
using namespace pal4::vulkan;
namespace {
// Independent scalar reference for the widened hot loop. Keep the exact
// [-w,w] / [0,w] tolerance, including cancellation at the near plane.
bool Reference(std::span<const AtomicVertex> mesh,const std::array<float,16>& m){
    unsigned common=63;
    for(const auto& vertex:mesh){
        const auto& p=vertex.position;
        const double v[]={p[0],p[1],p[2],1};
        double c[4]{};
        for(unsigned r=0;r<4;++r)for(unsigned i=0;i<4;++i)c[r]+=m[i*4+r]*v[i];
        for(double x:c)if(!std::isfinite(x))return false;
        const auto e=1e-5*(1+std::abs(c[0])+std::abs(c[1])+std::abs(c[2])+std::abs(c[3]));
        common&=unsigned(c[0] < -c[3]-e) | (unsigned(c[0]>c[3]+e)<<1) |
            (unsigned(c[1] < -c[3]-e)<<2) | (unsigned(c[1]>c[3]+e)<<3) |
            (unsigned(c[2] < -e)<<4) | (unsigned(c[2]>c[3]+e)<<5);
    }
    return !mesh.empty() && common!=0;
}
}
int main(){
 namespace prof=pal4::portable::profile;
 CHECK(!prof::ActorStats());
 {
     prof::FrameScope frame;
     auto* stats=prof::ActorStats();CHECK(stats);
     stats->skinInputs=4;stats->gpuInputs=2;
     stats->Clip(true,true,.25);stats->Clip(true,false,.5);stats->Clip(false,true,.125);
     CHECK(stats->clipTests==3 && stats->gpuClipTests==2 && stats->gpuRejected==1);
     CHECK(stats->clipRejected==2 && stats->clipMs==.875);
     {prof::Scope sort("vulkan.queue.sort");}
     prof::current.events[0].duration_ms=.125;
     std::ostringstream trace;
     prof::WriteActorSubmission(trace,prof::current);
     CHECK(trace.str().find(" skin.past_clip=2")!=std::string::npos);
     CHECK(trace.str().find(" queue.sort_ms=0.125")!=std::string::npos);
 }
 CHECK(!prof::ActorStats());
 {
     prof::FrameScope frame;
     CHECK(!prof::ActorStats()->skinInputs && !prof::ActorStats()->clipTests);
 }
 const std::array<float,16> m={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 std::array<AtomicVertex,2> v{}; v[0].position={2,0,.5f};v[1].position={3,0,.5f};
 CHECK(AtomicOutsideClip(v,m));
 {
     RigidEffectBounds box;
     const std::array<float,12> identity{1,0,0,0,1,0,0,0,1,0,0,0};
     CHECK(!box.Checked() && !box.Outside(identity,m));
     box.Build(2,[&](int i,auto& p){p=v[i].position;return true;});
     CHECK(box.Checked() && box.Outside(identity,m));
     auto pose=identity;
     pose[9]=-2;
     CHECK(!box.Outside(pose,m)); // same mesh, new bone
     pose[9]=-1;
     CHECK(!box.Outside(pose,m));
     auto centered=m;
     ApplyEffectPixelCenter(centered,1280,720);
     CHECK(box.Outside(pose,centered));
     pose[0]=std::numeric_limits<float>::infinity();
     CHECK(!box.Outside(pose,m));
     box.Build(2,[](int,auto&){return false;});
     CHECK(!box.Outside(identity,m));
     std::mt19937 random(146);
     std::uniform_real_distribution<float> value(-2.f,2.f);
     std::array<AtomicVertex,5> bind{},posed{};
     int rejected=0;
     for(unsigned trial=0;trial<10000;++trial){
         for(auto& vertex:bind)for(auto& x:vertex.position)x=value(random)*.1f;
         box.Build(int(bind.size()),[&](int i,auto& p){p=bind[i].position;return true;});
         auto projection=m;
         for(float& x:projection)x=value(random);
         for(float& x:pose)x=value(random);
         ApplyEffectPixelCenter(projection,1280,720);
         if(!box.Outside(pose,projection))continue;
         ++rejected;
         for(unsigned i=0;i<bind.size();++i){
             const auto& p=bind[i].position;
             for(unsigned j=0;j<3;++j)
                 posed[i].position[j]=pose[j]*p[0]+pose[3+j]*p[1]+pose[6+j]*p[2]+pose[9+j];
         }
         CHECK(Reference(posed,projection));
     }
     CHECK(rejected>1000);
 }
 SkinClipTransform skin;
 const auto bind=[](const AtomicVertex& a){return a.position;};
 CHECK(!skin.Outside({},m,bind));
 CHECK(skin.Outside(v,m,bind));
 CHECK(!skin.Outside(v,m,[](const AtomicVertex& a){auto p=a.position;p[0]-=2;return p;}));
 CHECK(skin.Outside(v,m,bind));
 auto bad=m;bad[0]=-2;bad[14]=std::numeric_limits<float>::infinity();
 CHECK(!skin.Outside(v,bad,bind) && !skin.Outside(v,bad,bind));
 CHECK(skin.Outside(v,m,bind));
 auto edge=m;edge[12]=-1;
 CHECK(!skin.Outside(v,edge,bind)); // exactly on the right clip plane
 edge[12]+=.00001f;CHECK(!skin.Outside(v,edge,bind));
 edge[12]+=.0001f;CHECK(skin.Outside(v,edge,bind));
 {
     StaticClipBounds bounds;
     CHECK(bounds.Outside(v,m) && bounds.Outside(v,m));
     auto shifted=m;shifted[12]=-2;
     CHECK(!bounds.Outside(v,shifted));
     shifted[0]=std::numeric_limits<float>::infinity();
     CHECK(!bounds.Outside(v,shifted));
     CHECK(bounds.Outside(v,m));
     CHECK(!StaticClipBounds{}.Outside({},m));
 }
 {
     StaticClipResult clip;
     CHECK(clip.Outside(v,m) && clip.Outside(v,m));
     auto rotated=m;rotated[12]=-2;
     CHECK(!clip.Outside(v,rotated) && !clip.Outside(v,rotated));
     CHECK(clip.Outside(v,m));
 }
 // The bind mesh is outside but the GPU pose moves a vertex into view.
 CHECK(!OutsideClip(v,m,[](const AtomicVertex& vertex){
     auto p=vertex.position;p[0]-=2;return p;
 }));
 CHECK(OutsideClip(v,m,[](const AtomicVertex& vertex){
     auto p=vertex.position;p[0]-=5;return p;
 }));
 // A CPU-skinned vertex crosses the side and then the near plane.
 v[1].position={.5f,0,.5f};CHECK(!AtomicOutsideClip(v,m));
 v[0].position={0,0,-1};v[1].position={0,0,-.5f};CHECK(AtomicOutsideClip(v,m));
 v[1].position[2]=0;CHECK(!AtomicOutsideClip(v,m));
 CHECK(!StaticClipBounds{}.Outside(v,m));
 v[0].position[0]=std::numeric_limits<float>::quiet_NaN();CHECK(!AtomicOutsideClip(v,m));
 CHECK(!skin.Outside(v,m,bind));
 CHECK(!StaticClipBounds{}.Outside(v,m));
 // Conservative culling is asymmetric: keeping extra draws is legal;
 // rejecting a draw retained by the full vertex test is not.
 std::mt19937 random(0x4812);
 std::uniform_real_distribution<float> unit(-1.f,1.f);
 unsigned rejected=0,retained=0;
 for(unsigned trial=0;trial<512;++trial){
     std::array<AtomicVertex,24> mesh{};
     const float scale=std::ldexp(1.f,int(trial%25)-12);
     const std::array<float,3> origin={unit(random),unit(random),unit(random)};
     for(auto& vertex:mesh)for(int i=0;i<3;++i)
         vertex.position[i]=(origin[i]+.3f*unit(random))*scale;
     StaticClipBounds bounds;
     for(unsigned camera=0;camera<32;++camera){
         auto projection=m;
         for(unsigned k=0;k<16;++k)projection[k]=unit(random)*(k<12?1/scale:1.f);
         const auto outside=bounds.Outside(mesh,projection);
         const bool expected=Reference(mesh,projection);
         CHECK(AtomicOutsideClip(mesh,projection)==expected);
         CHECK(skin.Outside(mesh,projection,bind)==expected);
         CHECK(skin.Outside(mesh,projection,bind)==expected);
         CHECK(outside==bounds.Outside(mesh,projection));
         if(outside){++rejected;CHECK(AtomicOutsideClip(mesh,projection));}
         else ++retained;
     }
 }
 CHECK(rejected>1000 && retained>1000);
}
