#include "../../render/vulkan/foliage_lod.h"
#include <stdexcept>

namespace {
using namespace pal4::vulkan;
void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}

// Minimal read-only RW-shaped fixture. Use the original two-sided strip
// pattern including the repeated indices between its two faces.
struct V {float x,y,z;};
struct UV {float u,v;};
struct Rgba {std::uint8_t red=255,green=255,blue=255,alpha=255;};
struct Raster {
    static constexpr int C8888=5;
    int format=C8888,depth=32,width=4,height=1,stride=16;
    std::uint8_t pixels[16]={0,0,0,255,0,0,0,255,0,0,0,0,255,255,255,255};
};
struct Texture {Raster* raster;std::uint32_t filterAddressing=2;};
struct Material {
    Texture* texture;
    Rgba color;
    struct {float ambient=1,specular=0,diffuse=1;} surfaceProps;
    void* pipeline{};
};
struct Matrix {V right{1,0,0},up{0,1,0},at{0,0,1},pos{};};
struct Frame {
    Frame* parent{};
    Matrix ltm;
    Frame* getParent() const{return parent;}
    Matrix* getLTM(){return &ltm;}
};
struct Mesh {unsigned numIndices=11;std::uint16_t* indices;Material* material;};
struct Header {
    unsigned flags=1,numMeshes=1;
    Mesh mesh;
    Mesh* getMeshes(){return &mesh;}
};
struct Morph {V* vertices;};
struct Geometry {
    int numVertices=8,numTriangles=4,numTexCoordSets=1,numMorphTargets=1;
    std::uint32_t flags=0x10037;
    Morph* morphTargets;
    UV* texCoords[1];
    Rgba* colors{};
    Header* meshHeader;
    struct {int numMaterials=1;} matList;
};
struct Atomic {
    Frame* frame;
    Geometry* geometry;
    Frame* getFrame() const{return frame;}
};
struct Card {
    Material mat{};
    Frame frame;
    V p[8]{};
    UV uv[8]{};
    Morph morph{p};
    std::uint16_t indices[12]{5,5,7,1,3,3,2,2,6,0,4};
    Header header{};
    Geometry geometry{};
    Atomic atomic{&frame,&geometry};
    Card(){
        for(unsigned i=0;i<8;++i){
            p[i]={i&2?1.f:-1.f,i&4?-1.f:1.f,0};
            uv[i]={i&2?1.f:.4f,i&4?.1f:.85f};
        }
        header.mesh.indices=indices;header.mesh.material=&mat;
        geometry.morphTargets=&morph;geometry.texCoords[0]=uv;geometry.meshHeader=&header;
    }
};
struct Cross {
    Raster raster;
    Texture texture{&raster};
    Frame parent;
    Card a,b;
    Cross(){
        a.frame.parent=b.frame.parent=&parent;
        a.mat.texture=b.mat.texture=&texture;
        b.frame.ltm.right={0,0,1};b.frame.ltm.at={-1,0,0};
    }
    FoliageLod Build(){
        FoliageLodBuilder builder;builder.Add(2,a.atomic);builder.Add(8,b.atomic);
        return builder.Build(9);
    }
};

void Pairing(){
    Cross x;
    auto lod=x.Build();
    Check(lod.PairCount()==1 && lod.Mate(2)==8 && lod.Mate(8)==2,"equivalent distinct RW materials were not paired");
    Check(lod.Mate(1)==FoliageLod::none && lod.Mate(9)==FoliageLod::none,"uncatalogued ordinal acquired a mate");
    Check(lod.Unchanged(2,x.a.atomic) && lod.Unchanged(8,x.b.atomic),"static members rejected");
    x.a.frame.ltm.pos.x=.001f;
    Check(!lod.Unchanged(2,x.a.atomic),"live transform ignored");
    x.a.frame.ltm.pos.x=0;x.a.uv[0].u+=.01f;
    Check(!lod.Unchanged(2,x.a.atomic),"animated UV ignored");
    x.a.uv[0].u=.4f;x.b.mat.color.alpha=100;
    Check(!lod.Unchanged(8,x.b.atomic),"material fade ignored");
    x.b.mat.color.alpha=255;
    FoliageLodBuilder builder;
    builder.Add(2,x.a.atomic);builder.Add(8,x.b.atomic);builder.Add(4,x.a.atomic);
    Check(!builder.Build(9).PairCount(),"larger sibling cluster was arbitrarily paired");
}

template<class Change> void Reject(Change change,const char* reason){
    Cross x;change(x);Check(x.Build().PairCount()==0,reason);
}
void InvalidInputs(){
    Reject([](Cross& x){x.a.frame.parent=&x.b.frame;},"different parents");
    Reject([](Cross& x){x.b.frame.ltm=x.a.frame.ltm;},"parallel sheets");
    Reject([](Cross& x){x.b.frame.ltm.pos.x=.25f;},"offset centers");
    Reject([](Cross& x){x.b.frame.ltm.up.y=1.25f;},"mismatched dimensions");
    Reject([](Cross& x){x.b.frame.ltm.right={.5f,0,.866f};},"oblique sheets");
    Reject([](Cross& x){x.a.p[7].z=.01f;},"opposite side is a different surface");
    Reject([](Cross& x){x.a.p[6].z=x.a.p[7].z=.3f;},"warped quad");
    Reject([](Cross& x){x.b.indices[1]=8;},"invalid BinMesh index");
    Reject([](Cross& x){x.b.header.mesh.numIndices=9;},"missing reverse face");
    Reject([](Cross& x){x.b.header.numMeshes=2;},"multiple material meshes");
    Reject([](Cross& x){x.b.geometry.numMorphTargets=2;},"morphing geometry");
    Reject([](Cross& x){x.b.mat.surfaceProps.diffuse=.9f;},"material mismatch");
    Reject([](Cross& x){x.b.mat.color.red=10;},"tint mismatch");
    Reject([](Cross& x){x.raster.pixels[11]=255;},"opaque texture");
    Reject([](Cross& x){x.raster.pixels[11]=255;x.raster.pixels[3]=0;},"hole outside sampled atlas region");
    Reject([](Cross& x){x.raster.pixels[15]=90;},"no solid coverage");
    Reject([](Cross& x){for(auto& uv:x.b.uv)uv.u+=.01f;},"different atlas region");
    Reject([](Cross& x){x.b.uv[3].u=std::numeric_limits<float>::quiet_NaN();},"invalid UV");
    Rgba colors[8]{};colors[4].red=colors[5].red=50;
    Reject([&](Cross& x){x.b.geometry.colors=colors;},"different vertex colors");
    Texture other{};
    Reject([&](Cross& x){other=x.texture;x.b.mat.texture=&other;},"independent texture binding");
}

void Hysteresis(){
    Cross x;auto lod=x.Build();
    const auto both=FoliageLod::none;
    const std::array<float,3> forward{0,0,1};
    const auto choose=[&](float horizontal,float depth){
        return lod.Preferred(2,{horizontal,0,-depth},forward,960);
    };
    Check(choose(0,30)==both && choose(0,54)==both,"near cross lost a sheet");
    Check(choose(0,100)==2 && lod.Preferred(8,{0,0,-100},forward,960)==2,"pair disagrees on front sheet");
    Check(choose(0,54)==2 && choose(0,43)==both,"distance hysteresis failed");
    Check(choose(0,100)==2 && choose(105,100)==2,"angle jitter switched sheets");
    Check(choose(140,100)==8 && choose(95,100)==8 && choose(65,100)==2,"face hysteresis failed");
    lod.Reset(8);
    Check(choose(0,54)==both,"reset did not apply to both sheets");
    Check(choose(0,-100)==both && choose(0,0)==both,"rear/near intersection accepted");
    Check(lod.Preferred(8,{0,-100,0},{0,1,0},960)==both,"view along cross axis");
    Check(lod.Preferred(2,{0,0,-100},forward,0)==both,"invalid focal length");
    Check(lod.Preferred(2,{0,0,-100},forward,std::numeric_limits<float>::infinity())==both,"infinite focal length");
}
void RecordedOnly(){
    Cross x;auto lod=x.Build();
    // clip.z = world.z + 99.9, clip.w = world.z + 100. The near and
    // far tests must keep the common z terms correlated.
    std::array<float,16> projection{1,0,0,0, 0,1,0,0, 0,0,1,1, 0,0,99.9f,100};
    Check(lod.InView(2,projection),"interior perspective cross rejected");
    projection[12]=99;
    Check(!lod.InView(8,projection),"edge-clipped preferred sheet trusted");
    projection[12]=0;projection[14]=1;
    Check(!lod.InView(2,projection),"near-clipped preferred sheet trusted");
    projection[14]=100;
    Check(!lod.InView(8,projection),"far boundary trusted");

    struct Signature {
        int frame,pass,camera,projection,culling,color;
        bool operator==(const Signature&) const=default;
    };
    FoliageDrawRecord<Signature> record;
    const Signature first{1,2,3,4,5,6};
    Check(!record.Before(8,2,first).skip,"nonpreferred first card disappeared");
    auto culled=record.Before(2,2,first);
    Check(!culled.skip && !record.Before(8,2,first).skip,"culled card counted as drawn");
    auto drawn=record.Before(2,2,first);
    culled.Drawn();
    Check(!record.Before(8,2,first).skip,"stale draw confirmed another candidate");
    drawn.Drawn();
    Check(record.Before(8,2,first).skip,"successful preferred draw not reused");
    for(auto field:{&Signature::frame,&Signature::pass,&Signature::camera,&Signature::projection,
                    &Signature::culling,&Signature::color}){
        auto changed=first;++(changed.*field);
        Check(!record.Before(8,2,changed).skip,"different draw state reused previous card");
    }
    Check(!record.Before(8,FoliageLod::none,first).skip && !record.Before(8,2,first).skip,
          "uncertain draw retained suppression evidence");
}
}
int main(){Pairing();InvalidInputs();Hysteresis();RecordedOnly();}
