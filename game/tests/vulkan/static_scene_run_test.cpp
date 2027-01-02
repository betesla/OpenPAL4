#include "../../render/vulkan/static_scene_run.h"
#include "../../render/vulkan/static_mesh_cache.h"
#include "../../render/vulkan/bsp_packet.h"

#include <stdexcept>

namespace {
using namespace pal4::vulkan;

void Check(bool ok,const char* reason){
    if(!ok)throw std::runtime_error(reason);
}

void CheckBspPacket(){
    struct Point {float x,y,z;};
    struct Ltm {Point right,up,at,pos;};
    Ltm pose{{1,0,0},{0,1,0},{0,0,1},{0,0,0}};
    Check(BspPacketView::Identity(pose),"identity BSP pose");
    pose.pos.x=-0.f;
    Check(!BspPacketView::Identity(pose),"changed zero sign");
    pose.pos.x=1.f;
    Check(!BspPacketView::Identity(pose),"translated frame");
    struct Vertex {std::array<float,3> position;};
    BspPacketView view;
    BspPacketBounds bounds;
    const auto box=[&](Vertex a,Vertex b){
        bounds.Prepare(std::array{a,b});
        return view.Outside(bounds);
    };
    Check(!box({{2,0,0}},{{3,0,1}}),"no camera");
    view.Set(BspPacketView::identity);
    for(unsigned axis=0;axis<3;++axis)for(float dir:{-1.f,1.f}){
        Vertex a{{0,0,.5f}},b=a;
        a.position[axis]=2*dir;
        b.position[axis]=3*dir;
        Check(box(a,b),"fully outside clip plane");
        b.position[axis]=axis==2 && dir<0?0:dir;
        Check(!box(a,b),"mixed merged packet touches plane");
        b.position[axis]+=1.e-6f*dir;
        Check(!box(a,b),"clip rounding guard");
    }
    auto p=BspPacketView::identity;
    p[11]=1;p[15]=0;p[10]=.5f; // w=z
    view.Set(p);
    Check(!box({{0,0,-1}},{{0,0,2}}),"near crossing");
    Check(box({{0,0,-2}},{{0,0,-1}}),"behind eye");
    p[0]=1;p[8]=1;p[12]=.1f;
    view.Set(p);
    Check(box({{0,0,1}},{{.1f,0,100}}),"x exceeds w over long sloped bounds");
    Check(!box({{-.2f,0,1}},{{.1f,0,100}}),"varying support corner retained");
    p=BspPacketView::identity;
    p[12]=-16000.f;
    view.Set(p);
    Check(!box({{16001.01f,0,0}},{{16001.02f,0,1}}),"cancellation margin");
    Check(box({{16002,0,0}},{{16003,0,1}}),"world coordinate offset");
    view.Reset();
    Check(!view.Outside(bounds),"invalidated projection");
    p[4]=std::numeric_limits<float>::quiet_NaN();
    view.Set(p);
    Check(!view.Ready() && !view.Outside(bounds),"invalid replacement matrix");
    view.Set(BspPacketView::identity);
    Check(!box({{2,0,0}},{{3,p[4],1}}),"nonfinite input invalidates packet");
    bounds.Prepare(std::array<Vertex,0>{});
    Check(!bounds.ready && !view.Outside(bounds),"empty packet");
}

void CheckRun(){
    int deviceA{},deviceB{};
    int prepares{},products{};
    bool main=true;
    const auto prepare=[&]{++prepares;return main;};
    StaticSceneRun::Matrix pose{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const auto product=[&]{
        auto result=pose;
        result[0]=static_cast<float>(++products);
        return result;
    };
    Check(!StaticSceneRun::Current(),"initial state");
    {
        StaticSceneRun run(true);
        Check(!StaticSceneRun::PreparedFor(&deviceA),"lazy prepare");
        for(int i=0;i<1200;++i){
            run.PrepareFor(&deviceA,prepare);
            Check(StaticSceneRun::PreparedFor(&deviceA)==&run && run.MainTarget(),"prepared main");
            Check(run.Project(pose,product)[0]==1,"same pose");
        }
        Check(prepares==1 && products==1,"one prepare and product per BSP run");
        pose[12]=-0.f;
        Check(run.Project(pose,product)[0]==2,"signed zero differs");
        pose[12]=42;
        Check(run.Project(pose,product)[12]==42 && products==3,"updated live translation");
        main=false;
        run.PrepareFor(&deviceB,prepare);
        Check(!StaticSceneRun::PreparedFor(&deviceA) && !run.MainTarget(),"other device target");
        Check(run.Project(pose,product)[0]==4,"same pose other device");
        StaticSceneRun::Invalidate(&deviceA);
        Check(StaticSceneRun::PreparedFor(&deviceB)==&run,"unrelated VP");
        StaticSceneRun::Invalidate(&deviceB);
        run.PrepareFor(&deviceB,prepare);
        Check(prepares==3 && run.Project(pose,product)[0]==5,"explicit VP change");
        {
            StaticSceneRun callback(false);
            Check(!StaticSceneRun::Current(),"untrusted callback");
            main=true;
        }
        Check(StaticSceneRun::Current()==&run && !StaticSceneRun::PreparedFor(&deviceB),"callback invalidates");
        run.PrepareFor(&deviceB,prepare);
        Check(run.MainTarget() && run.Project(pose,product)[0]==6,"new target after callback");
        try {
            StaticSceneRun nested(true);
            nested.PrepareFor(&deviceB,prepare);
            Check(nested.Project(pose,product)[0]==7,"nested product");
            throw 1;
        }catch(int){}
        Check(StaticSceneRun::Current()==&run && !StaticSceneRun::PreparedFor(&deviceB),"nested unwind");
        try {
            run.PrepareFor(&deviceB,[]()->bool{throw 1;});
        }catch(int){}
        Check(!StaticSceneRun::PreparedFor(&deviceB),"failed preparation");
        run.PrepareFor(&deviceB,prepare);
        Check(run.Project(pose,product)[0]==8,"retry after failed preparation");
    }
    Check(!StaticSceneRun::Current(),"run end");
}

void CheckLiveSkinView(){
    ScenePoseProduct projection;
    ScenePoseProduct::Matrix installed{},live{},pose{};
    int installs{},products{},targetQueries{};
    bool main=true;
    const auto install=[&](const auto& vp){
        projection.Reset();
        installed=vp;
        ++installs;
    };
    const auto draw=[&]{
        if(!projection.MatchesView(installed,live))install(live);
        const auto mvp=projection.Project(pose,[&]{
            ++products;
            auto result=installed;
            result[12]+=pose[12];
            return result;
        });
        ++targetQueries;
        return main?mvp[12]:-1.f;
    };
    live[12]=1;
    for(int i=0;i<245;++i)Check(draw()==1,"repeated native skin pose");
    Check(installs==1 && products==1 && targetQueries==245,"only the product is reusable");
    main=false;
    Check(draw()==-1 && products==1,"offscreen with identical VP");
    live[12]=3;
    main=true;
    Check(draw()==3 && products==2,"callback changed camera");
    pose[12]=4;
    Check(draw()==7 && products==3 && installs==2,"callback changed transform");
    live[15]=-0.f;
    Check(draw()==7 && products==4 && installs==3,"VP signed zero change");
    install(live);
    Check(draw()==7 && products==5,"explicit view reset");
    projection.Reset();
    Check(draw()==7 && products==6,"new frame");
}

void CheckLease(){
    int storage[2]{};
    auto owner=std::make_shared<int>();
    std::shared_ptr<void> live(owner,&storage[0]);
    std::shared_ptr<void> alias(owner,&storage[1]);
    std::weak_ptr<void> cached=live;
    auto* address=live.get();
    const auto count=live.use_count();
    Check(SameStaticLease(cached,address,live) && live.use_count()==count,"same scene");
    Check(!SameStaticLease(cached,address,alias),"same owner different alias");
    std::shared_ptr<void> unrelated(std::make_shared<int>(),address);
    Check(!SameStaticLease(cached,address,unrelated),"different owner same address");
    live.reset();alias.reset();owner.reset();
    Check(!SameStaticLease(cached,address,unrelated),"expired owner reused address");
    Check(!SameStaticLease({},nullptr,{}),"no owner");
}

void CheckMeshHints(){
    StaticMeshHint hint;
    int keys[512]{};
    {
        StaticMeshCache<int> cache;
        Check(!cache.Resolve(keys,&hint),"never primed");
        cache.try_emplace(keys).first->second=42;
        auto* original=cache.Resolve(keys,&hint);
        Check(original && *original==42 && cache.Resolve(keys,nullptr)==original,"cold or unhinted lookup");
        for(int i=1;i<512;++i)cache.try_emplace(keys+i).first->second=i;
        Check(cache.Hinted(keys,hint)==original && cache.Resolve(keys,&hint)==original,"rehash changed mesh address");
        Check(!cache.Hinted(keys+1,hint),"prefetch crossed mesh keys");
        *original=73;
        Check(*cache.Resolve(keys,&hint)==73,"hint retained stale contents");
        Check(*cache.Resolve(keys+1,&hint)==1,"hint crossed mesh keys");
        auto second=hint;
        cache.erase(cache.find(keys+1));
        Check(!cache.Hinted(keys+1,hint) && !cache.Resolve(keys+1,&hint),"hint survived erase");
        cache.try_emplace(keys+1).first->second=89;
        Check(*cache.Resolve(keys+1,&second)==89,"copied hint survived erase and reinsertion");
        Check(*cache.Resolve(keys,&hint)==73,"unrelated erase lost valid entry");
        StaticMeshCache<int> another;
        another.try_emplace(keys).first->second=11;
        Check(*another.Resolve(keys,&hint)==11 && *cache.Resolve(keys,&hint)==73,"cross-device hint");
        // The CPU entry outlives a GPU buffer pool clear or recreation.
        // A reused geometry key must not recover the retired page.
        struct Buffers {int page{};};
        StaticMeshCache<Buffers> pages;
        pages.try_emplace(keys).first->second.page=18;
        Check(!pages.Hinted(keys,hint) && pages.Resolve(keys,&hint)->page==18,"cross-cache type");
        auto previous=hint;
        pages.clear();
        Check(pages.empty() && !pages.Resolve(keys,&hint),"page survived pool teardown");
        pages.try_emplace(keys).first->second.page=81;
        Check(pages.size()==1 && !pages.Hinted(keys,previous) &&
              pages.Resolve(keys,&previous)->page==81,"reused page after pool teardown");
        Check(*cache.Resolve(keys,&hint)==73,"buffer hint used for CPU mesh");
    }
    StaticMeshCache<int> recreated;
    recreated.try_emplace(keys).first->second=12;
    StaticMeshHint other;
    Check(*recreated.Resolve(keys,&other)==12 && *recreated.Resolve(keys,&hint)==12,"expired cache owner");
}
}

int main(){
    CheckBspPacket();
    CheckRun();
    CheckLiveSkinView();
    CheckLease();
    CheckMeshHints();
}
