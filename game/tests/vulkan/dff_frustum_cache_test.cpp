#include "../../render/vulkan/dff_serial_visibility.h"

#include <stdexcept>

namespace {
using namespace pal4::vulkan;

void Check(bool ok,const char* reason) {
    if(!ok)throw std::runtime_error(reason);
}

DffCameraKey Camera() {
    DffCameraKey key{};
    for(int i=0;i<6;++i){
        key[i][i/2]=(i%2)?-1.f:1.f;
        key[i][3]=10.f;
    }
    return key;
}

void CheckCameraKey() {
    DffFrustumCache cache;
    Check(!cache.Resolve({}).valid && !cache.Generation(),"no camera");
    const auto key=Camera();
    Check(cache.Resolve(key).valid,"valid camera");
    auto generation=cache.Generation();
    Check(generation!=0,"first generation");
    cache.Resolve(key);
    Check(generation==cache.Generation(),"identical camera");
    for(int i=0;i<6;++i)for(int j=0;j<4;++j){
        auto changed=key;
        changed[i][j]=changed[i][j]==0.f?-0.f:std::nextafter(changed[i][j],20.f);
        cache.Resolve(changed);
        Check(cache.Generation()>generation,"changed plane bit");
        generation=cache.Generation();
        cache.Resolve(key);
        Check(cache.Generation()>generation,"returning to old camera");
        generation=cache.Generation();
    }
    auto invalid=key;
    invalid[5][3]=std::numeric_limits<float>::quiet_NaN();
    Check(!cache.Resolve(invalid).valid && !cache.Generation(),"NaN camera");
    Check(cache.Resolve(key).valid && cache.Generation()>generation,"recovered camera");
}

void CheckClassification() {
    DffFrustumCache cache;
    DffCullMemo memo;
    const DffBounds bounds{{-1,-1,-1},{1,1,1},true};
    DffMatrix matrix{{{1,0,0},{0,1,0},{0,0,1},{0,0,0}}};
    auto box=PrepareDffWorldBox(bounds,matrix);
    std::size_t hits{},misses{};
    std::uint8_t hint=6;
    const auto test=[&](const DffCameraKey& key,bool hit,bool eligible=true){
        const auto& f=cache.Resolve(key);
        auto expectedHint=hint;
        const bool expected=DffOutsideFrustum(box,matrix,f,&expectedHint);
        const auto oldHits=hits,oldMisses=misses;
        const bool result=memo.Outside(cache.Generation(),box,matrix,f,hint,hits,misses);
        Check(expected==result && expectedHint==hint,"serial equivalence");
        Check(hits==oldHits+hit && misses==oldMisses+(eligible && !hit),"cache accounting");
        return result;
    };
    const auto key=Camera();
    Check(!test(key,false) && !test(key,true),"visible then queued");
    Check(!test(key,true),"next frame");
    matrix[3][2]=12;
    memo.Invalidate();
    box=PrepareDffWorldBox(bounds,matrix);
    Check(test(key,false) && test(key,true) && hint==4,"moved outside");
    hint=1;
    Check(test(key,false) && hint==4,"worker changed plane hint");
    auto moved=key;
    moved[4][3]=20;
    Check(!test(moved,false) && !test(moved,true),"camera changed before queue flush");
    Check(!test({},false,false),"missing camera fails open");
    Check(test(key,false),"camera restored");
    for(int i=-60;i<=60;++i){
        matrix[0][1]=0.125;
        matrix[3][0]=i*0.25;
        matrix[3][2]=0;
        memo.Invalidate();
        box=PrepareDffWorldBox(bounds,matrix);
        test(key,false);
        test(key,true);
    }
    memo.Invalidate();
    matrix[3][0]=1e45;
    box=PrepareDffWorldBox(bounds,matrix);
    test(key,false,false);
    test(key,false,false);
    matrix[3][0]=std::numeric_limits<double>::infinity();
    box=PrepareDffWorldBox(bounds,matrix);
    Check(!test(key,false,false),"invalid transform fails open");
}

struct Axis {float x,y,z;unsigned padding;};
struct Matrix {Axis right,up,at,pos;};
DffMatrix Expand(const Matrix& v) {
    return {{{v.right.x,v.right.y,v.right.z},{v.up.x,v.up.y,v.up.z},
             {v.at.x,v.at.y,v.at.z},{v.pos.x,v.pos.y,v.pos.z}}};
}

void CheckWorkerSnapshot() {
    bool busy=false;
    {
        DffSnapshotAccess owner(busy);
        Check(owner.owns && busy,"snapshot not acquired");
        {DffSnapshotAccess nested(busy);Check(!nested.owns,"nested snapshot access");}
        Check(busy,"nested release");
    }
    DffSnapshotAccess pending(busy,false);
    Check(!pending.owns && !busy,"pending worker access");

    struct Stats {
        std::size_t batchUsed{},batchVerified{},batchMismatch{},cacheHits{},cacheMisses{};
    } stats;
    DffFrustumCache cache;
    DffLiveBounds<Matrix> live;
    Matrix m{{1,0,0,1},{0,1,0,2},{0,0,1,3},{14,0,0,4}};
    const DffBounds bounds{{-1,-1,-1},{1,1,1},true};
    DffMatrix cold{};
    std::vector<DffCullBatchItem> inputs(1);
    auto camera=Camera();
    const auto compute=[&]{
        DffFrustumCache worker;
        return ComputeDffCullBatch(inputs,worker.Resolve(camera)).at(0);
    };
    const auto draw=[&](const DffCullBatchResult* result,bool used,bool verify=false){
        const auto& f=cache.Resolve(camera);
        auto hint=live.hint;
        const auto matrix=Expand(m);
        const bool expected=DffOutsideFrustum(PrepareDffWorldBox(bounds,matrix),matrix,f,&hint);
        stats={};
        const bool actual=live.OutsideSnapshot(m,bounds,cold,Expand,f,cache.Generation(),
                                              inputs[0],result,verify,stats);
        Check(actual==expected && live.hint==hint,"snapshot differs from serial");
        Check(stats.batchUsed==used && stats.batchVerified==(used && verify),"snapshot reuse");
    };
    draw(nullptr,false);
    Check(inputs[0].eligible && inputs[0].hint==0,"first detached snapshot");
    const auto before=cache.Resolve(camera);
    camera[0][1]=-0.f;
    Check(!SameDffFrustum(before,cache.Resolve(camera)),"signed zero mismatch");
    camera[0][3]=20;
    auto result=compute();
    draw(&result,true);
    draw(nullptr,false);
    Check(stats.cacheHits==1,"stationary memo after worker");
    result=compute();
    m.pos.y=18;
    draw(&result,false);
    Check(inputs[0].hint==2 && inputs[0].matrix==Expand(m),"moved LTM not published");
    camera[0][3]=10;
    result=compute();
    live.hint=0; // Two planes reject. The changed input determines which wins.
    draw(&result,false);
    Check(inputs[0].hint==0,"hint not republished");
    result=compute();
    result.culled=false;
    draw(&result,true,true);
    Check(stats.batchMismatch==1,"verification must catch corrupt result");
    result=compute();
    const auto old=inputs[0].matrix;
    m.pos.x=0;
    live.Refresh(m,bounds,cold,Expand); // Intervening queued draw.
    Check(inputs[0].matrix==old,"pending snapshot modified");
    m.pos.x=14;
    draw(&result,false); // Even A->B->A must invalidate.
    result=compute();
    m.up.y=std::numeric_limits<float>::infinity();
    draw(&result,false);
    m.up.y=1;m.right.y=.4f;m.pos={9,2,0,4};
    draw(&result,false);
    for(int i=-60;i<=60;++i){
        camera[0]={.8f,float(i)/64,.25f,7.f};
        result=compute();
        draw(&result,true,true);
        Check(!stats.batchMismatch,"rotation mismatch");
    }
}

void CheckRotatingLtm() {
    Matrix m{{.7f,.6f,-.3f,1},{-.4f,.8f,.2f,2},{.5f,-.1f,1.2f,3},{12,4,-7,4}};
    const DffBounds bounds{{-2,-3,-1},{4,2,1},true};
    DffFrustumCache cache;
    DffLiveBounds<Matrix> hot;
    DffMatrix cold{};
    std::size_t hits{},misses{};
    std::uint8_t expectedHint=6;
    auto check=[&](const DffCameraKey& camera,bool hit){
        const auto& f=cache.Resolve(camera);
        const auto reference=Expand(m);
        const auto expected=DffOutsideFrustum(PrepareDffWorldBox(bounds,reference),reference,f,&expectedHint);
        const auto h=hits,n=misses;
        const bool actual=hot.Outside(m,bounds,cold,Expand,f,cache.Generation(),hits,misses);
        Check(actual==expected && hot.hint==expectedHint,"padded LTM projection or reject order");
        Check(hits==h+hit && misses==n+!hit,"rotating LTM memo");
    };
    for(int i=-32;i<=32;++i){
        auto camera=Camera();
        camera[0]={.6f,.8f,float(i)/32,10};
        check(camera,false);
        check(camera,true);
        m.right.y+=.015625f;
        check(camera,false);
        m.pos.x=-m.pos.x;
        check(camera,false);
    }
}

void CheckSerialLayer() {
    struct Frame {DffMatrix ltm{{{1,0,0},{0,1,0},{0,0,1},{0,0,0}}};};
    struct Atomic {
        int* geometry;
        Frame* frame;
        bool renderCB{true};
        Frame* getFrame() const {return frame;}
    };
    using Binding=DffSerialBinding<Atomic,int,Frame>;
    const DffBounds bounds{{-1,-1,-1},{1,1,1},true};
    int geometry{},replacement{};
    Frame a,b;
    b.ltm[3][0]=15;
    Atomic first{&geometry,&a},second{&geometry,&b};
    std::array<Binding,3> entries{{{&first,&geometry},{},{&second,&geometry}}};
    std::array<DffLiveBounds<DffMatrix>,3> hot{};
    std::array<DffMatrix,3> cold{};
    DffFrustumCache cache;
    const auto validate=[&]{return Binding::Validate(entries,[](Atomic* p){return p->renderCB;});};
    const auto check=[&](DffCameraKey camera,unsigned visible,std::size_t expectedHits,std::size_t expectedMisses){
        Check(validate(),"default range");
        const auto& frustum=cache.Resolve(camera);
        std::size_t hits{},misses{};
        unsigned mask{};
        for(std::size_t i=0;i<entries.size();++i){
            const auto& entry=entries[i];
            if(!entry.atomic)continue;
            const bool outside=entry.frame && hot[i].Outside(entry.frame->ltm,bounds,cold[i],
                [](const DffMatrix& m){return m;},frustum,cache.Generation(),hits,misses);
            if(!outside)mask|=1u<<i;
        }
        Check(mask==visible && hits==expectedHits && misses==expectedMisses,"serial visibility or memo mismatch");
    };
    auto key=Camera();
    check(key,1,0,2);
    check(key,1,2,0);
    a.ltm[3][0]=-13; // Previously visible, same camera, same frame object.
    check(key,0,1,1);
    b.ltm[3][0]=9;
    b.ltm[1][0]=0.5;
    check(key,4,1,1);
    key[0]={0.8f,0.6f,0,5};
    key[1]={-0.8f,-0.6f,0,15};
    key[2]={-0.6f,0.8f,0,10};
    key[3]={0.6f,-0.8f,0,10};
    check(key,1,0,2);
    check(key,1,2,0);
    second.geometry=&replacement;
    check(key,5,1,0);
    second.geometry=&geometry;
    first.frame=nullptr;
    check(key,1,1,0);
    first.frame=&b;
    check(key,0,1,1);
    second.renderCB=false;
    Check(!validate(),"custom pipeline must reject the entire range");
    second.renderCB=true;
    first.frame=&a;
    check(key,1,1,1);
}
}

int main() {
    CheckCameraKey();
    CheckClassification();
    CheckWorkerSnapshot();
    CheckRotatingLtm();
    CheckSerialLayer();
}
