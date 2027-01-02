#include "../../render/vulkan/native_dff_frustum.h"
#include "../../render/vulkan/scene_detail.h"
#include "../../render/vulkan/native_identity_uv.h"
#include "../../render/vulkan/static_buffer_pages.h"
#include "../../render/vulkan/static_lease_tracker.h"
#include <cstdlib>
#define CHECK(x) do { if (!(x)) return EXIT_FAILURE; } while (false)
#include <limits>
#include <map>
#include <random>
using namespace pal4::vulkan;
// Full oriented-box projection is the reference for both the result and the
// remembered rejection plane. It always evaluates every term of the radius.
static bool FullProjection(const DffWorldBox& box,const DffMatrix& m,const DffValidatedFrustum& frustum,
                           std::uint8_t& hint) {
    if(!box.valid || !frustum.valid)return false;
    const unsigned first=box.reorderSafe && frustum.reorderSafe && hint<6?hint:6u;
    const auto rejects=[&](unsigned plane){
        const auto& p=frustum.planes[plane];
        double d=-p.distance,radius=0;
        for(unsigned i=0;i<3;++i)d+=p.normal[i]*box.world[i];
        for(unsigned j=0;j<3;++j){
            double axis=0;
            for(unsigned i=0;i<3;++i)axis+=p.normal[i]*m[j][i];
            radius+=std::abs(axis)*box.extent[j];
        }
        if(!std::isfinite(d) || !std::isfinite(radius))return -1;
        return int(d>radius+1e-4*(1+std::abs(d)+radius));
    };
    if(first<6 && rejects(first)==1){hint=static_cast<std::uint8_t>(first);return true;}
    for(unsigned i=0;i<6;++i){
        if(i==first)continue;
        const auto result=rejects(i);
        if(result<0)return false;
        if(result){hint=static_cast<std::uint8_t>(i);return true;}
    }
    return false;
}
int main() {
 {
    const DffMatrix model{{{1,0,0},{0,1,0},{0,0,1},{0,0,0}}};
    const auto small=PrepareDffWorldBox({{-30,-40,0},{30,40,0},true},model);
    CHECK(!DistantDetail(small,model,{0,0,100}));
    CHECK(DistantDetail(small,model,{0,0,4000}));
    CHECK(DistantDetail(small,model,{4000,0,0}));
    CHECK(!DistantDetail(small,model,{0,0,1560}));
    CHECK(DistantDetail(small,model,{0,0,1560},true));
    CHECK(!DistantDetail(small,model,{0,0,1519},true));
    CHECK(!DistantDetail({},model,{0,0,4000},true));
    CHECK(!DistantDetail(small,model,{0,std::numeric_limits<double>::quiet_NaN(),0}));
    CHECK(!DistantDetail({},model,{4000,0,0}));
    auto scaled=model;scaled[0][0]=20;
    CHECK(!DistantDetail(PrepareDffWorldBox({{-30,-40,0},{30,40,0},true},scaled),scaled,{0,0,4000}));
 }
 // Thousands of meshes can share a scene lease. Track only distinct owners,
 // and do not retain either the scene or an entry replaced under a reused key.
 StaticLeaseTracker leases;std::map<int,std::weak_ptr<void>> meshes;
 auto first=std::make_shared<int>(1),second=std::make_shared<int>(2);
 for(int i=0;i<4000;++i){leases.Track(first);meshes[i]=first;}
 leases.Track(second);meshes[4000]=second;
 CHECK(leases.Size()==2 && !leases.RemoveExpired());
 auto replacement=std::make_shared<int>(3);leases.Track(replacement);meshes[0]=replacement;
 first.reset();CHECK(leases.RemoveExpired());
 for(auto it=meshes.begin();it!=meshes.end();)if(it->second.expired())it=meshes.erase(it);else ++it;
 CHECK(meshes.size()==2 && !meshes.at(0).expired() && !meshes.at(4000).expired());
 CHECK(!leases.RemoveExpired());second.reset();CHECK(leases.RemoveExpired());
 StaticPageBlocks page(130);
 const auto a=page.Allocate(65),secondBlock=page.Allocate(60);CHECK(a && *a==0 && secondBlock && *secondBlock==65);
 CHECK(!page.Allocate(6));page.Free(*a,65);const auto c=page.Allocate(64);CHECK(c && *c==0);
 page.Free(*secondBlock,60);page.Free(*c,64);CHECK(page.Empty());
 const auto full=page.Allocate(130);CHECK(full && *full==0);page.Free(*full,130);CHECK(page.Empty());
 const auto left=page.Allocate(40),middle=page.Allocate(20),right=page.Allocate(64);
 CHECK(left && middle && right);page.Free(*left,40);page.Free(*middle,20);
 const auto joined=page.Allocate(50);CHECK(joined && *joined==0);
 struct Uv {float u,v;};
 std::array<Uv,2> uv{{{.25f,.5f},{0.f,1.f}}};
 const std::span<const Uv> original(uv);
 CHECK(IdentityUvBitsSafe(original));CHECK(IdentityUvUnchanged(original,uv.data(),true));
 auto changed=uv;changed[1].u=.125f;CHECK(!IdentityUvUnchanged(original,changed.data(),true));
 changed=uv;changed[0].u=-0.f;CHECK(!IdentityUvBitsSafe(std::span<const Uv>(changed)));
 changed[0].u=std::numeric_limits<float>::quiet_NaN();CHECK(!IdentityUvBitsSafe(std::span<const Uv>(changed)));
 changed[0].u=std::numeric_limits<float>::denorm_min();CHECK(!IdentityUvBitsSafe(std::span<const Uv>(changed)));
 DffBounds b{{-1,-1,-1},{1,1,1},true};
 std::array<std::array<double,3>,4> m{{{1,0,0},{0,1,0},{0,0,1},{0,0,0}}};
 std::array<DffFrustumPlane,6> p{{{{1,0,0},2},{{-1,0,0},2},{{0,1,0},2},{{0,-1,0},2},{{0,0,1},2},{{0,0,-1},2}}};
 CHECK(!DffOutsideFrustum(b,m,p)); m[3][0]=4; CHECK(DffOutsideFrustum(b,m,p));
 m[3][0]=3; CHECK(!DffOutsideFrustum(b,m,p));
 m[0][0]=3; m[3][0]=4; CHECK(!DffOutsideFrustum(b,m,p));
 m[0][0]=1; m[1][0]=2; CHECK(!DffOutsideFrustum(b,m,p));
 b.valid=false; m[3][0]=100; CHECK(!DffOutsideFrustum(b,m,p));
 b.valid=true;
 const DffValidatedFrustum cached(p);CHECK(cached.valid);CHECK(DffOutsideFrustum(b,m,cached));
 p[5].distance=std::numeric_limits<double>::quiet_NaN();
 CHECK(!DffOutsideFrustum(b,m,p));CHECK(DffOutsideFrustum(b,m,cached));
 const DffValidatedFrustum invalid(p);CHECK(!invalid.valid);CHECK(!DffOutsideFrustum(b,m,invalid));
 // A remembered rejecting plane is only an ordering hint: a moved object,
 // changed camera, touching boundary, or invalid frustum must be rechecked.
 p[5].distance=2;
 DffValidatedFrustum live(p);std::uint8_t hint=6;
 m={{{1,0,0},{0,1,0},{0,0,1},{0,0,8}}};
 auto box=PrepareDffWorldBox(b,m);
 CHECK(DffOutsideFrustum(box,m,live,&hint) && hint==4);
 m[3][2]=0;box=PrepareDffWorldBox(b,m);
 CHECK(!DffOutsideFrustum(box,m,live,&hint));
 m[3][0]=-8;box=PrepareDffWorldBox(b,m);
 CHECK(DffOutsideFrustum(box,m,live,&hint) && hint==1);
 m[3][0]=-3;box=PrepareDffWorldBox(b,m);
 CHECK(!DffOutsideFrustum(box,m,live,&hint));
 CHECK(!DffOutsideFrustum(box,m,invalid,&hint));
 m[3][0]=1e100;box=PrepareDffWorldBox(b,m);
 CHECK(!box.reorderSafe && DffOutsideFrustum(box,m,live,&hint)==DffOutsideFrustum(box,m,live));
 for(int x=-5;x<=5;++x)for(int y=-5;y<=5;++y)for(int z=-5;z<=5;++z){
  m[3]={double(x),double(y),double(z)};box=PrepareDffWorldBox(b,m);
  const bool expected=DffOutsideFrustum(box,m,live);
  for(std::uint8_t plane=0;plane<7;++plane){auto candidate=plane;CHECK(DffOutsideFrustum(box,m,live,&candidate)==expected);}
 }
 std::mt19937 random(4102);
 std::uniform_real_distribution<double> coord(-20,20);
 for(unsigned n=0;n<24000;++n){
    DffMatrix transform{{{1,0,0},{0,-1,0},{0,0,1},{coord(random),coord(random),coord(random)}}};
    if(n%3)transform[0][1]=coord(random);
    if(n%3==2)transform[2][2]=coord(random);
    if(n%997==0)transform[0][1]=1e170;
    DffBounds bounds{{-2,-4,-3},{1,2,7},true};
    const auto prepared=PrepareDffWorldBox(bounds,transform);
    for(auto& plane:p)plane={{coord(random),coord(random),coord(random)},coord(random)};
    const DffValidatedFrustum camera(p);
    auto expectedHint=static_cast<std::uint8_t>(n%8),actualHint=expectedHint;
    const auto expected=FullProjection(prepared,transform,camera,expectedHint);
    CHECK(DffOutsideFrustum(prepared,transform,camera,&actualHint)==expected && actualHint==expectedHint);
 }
}
