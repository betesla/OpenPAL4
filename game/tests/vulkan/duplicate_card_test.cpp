#include "../../render/vulkan/duplicate_card.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using pal4::vulkan::DuplicateCard;
using Matrix=std::array<float,16>;
constexpr Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
struct Vertex {
    std::array<float,3> position;
    std::array<float,2> uv;
    std::array<float,4> color{1,1,1,1};
    std::array<float,2> lightUv{};
};
struct Batch {unsigned firstIndex{},indexCount{12};};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    std::vector<Batch> batches{{}};
};
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
Mesh Quad(){
    Mesh m;
    m.vertices={{{-.65f,-.45f,.5f},{0,0}},{{.65f,.45f,.5f},{1,1}},
                {{-.65f,.45f,.5f},{0,1}},{{.65f,-.45f,.5f},{1,0}}};
    for(unsigned i=0;i<4;++i){const auto copy=m.vertices[i];m.vertices.push_back(copy);}
    m.indices={0,1,2,1,0,3,6,5,4,4,5,7};
    return m;
}
void Reject(const Mesh& mesh,const char* message){
    Check(DuplicateCard::Prepare(mesh).FoldedIndexCount(mesh,identity)==0,message);
}
}

int main(){
    static_assert(sizeof(DuplicateCard)<=4);
    const auto quad=Quad();
    const auto card=DuplicateCard::Prepare(quad);
    Check(card.FoldedIndexCount(quad,identity)==6,"split reversed vertices not recognized");
    Matrix mirror=identity;mirror[0]=-1.f;
    Check(card.FoldedIndexCount(quad,mirror)==6,"mirrored pose changed card validity");
    Matrix edge=identity;edge[0]=.0001f;
    Check(!card.FoldedIndexCount(quad,edge),"ambiguous subpixel orientation accepted");
    Matrix near=identity;near[2]=1.f;
    Check(!card.FoldedIndexCount(quad,near),"near plane crossing accepted");
    Matrix far=identity;far[14]=.6f;
    Check(!card.FoldedIndexCount(quad,far),"far plane crossing accepted");
    Matrix behind=identity;behind[3]=2.f;
    Check(!card.FoldedIndexCount(quad,behind),"eye crossing accepted");
    Matrix invalid=identity;invalid[8]=std::numeric_limits<float>::infinity();
    Check(!card.FoldedIndexCount(quad,invalid),"nonfinite projection accepted");
    Check(card.FoldedIndexCount(quad,identity)==6,"bad view poisoned subsequent draws");

    // Two crossed quads, each followed immediately by its reversed copy.
    // Only the first quad straddles the eye plane in this projection.
    auto pair=quad;
    for(auto vertex:quad.vertices){
        vertex.position[0]*=.4f;
        vertex.color={.5f,.125f,1,1};
        pair.vertices.push_back(vertex);
    }
    for(auto i:quad.indices)pair.indices.push_back(i+8);
    pair.batches[0].indexCount=24;
    const auto crossed=DuplicateCard::Prepare(pair);
    Check(crossed.FoldedIndexCount(pair,identity)==12,"crossed card pair");
    Check(crossed.FoldedIndexCount(pair,behind)==12,"eye crossing broke homogeneous edge test");
    Check(crossed.FoldedIndexCount(pair,mirror)==12,"mirrored pair");
    Check(!crossed.FoldedIndexCount(pair,invalid),"nonfinite pair transform");
    Check(!crossed.FoldedIndexCount(pair,edge),"unstable pair edge");
    auto broken=pair;
    std::swap_ranges(broken.indices.begin()+6,broken.indices.begin()+12,broken.indices.begin()+12);
    Reject(broken,"interleaved back faces");
    broken=pair;broken.vertices[14].color[0]=0;
    Reject(broken,"second leaf back tint mismatch");
    broken=pair;broken.vertices[10].position=broken.vertices[14].position=broken.vertices[11].position;
    Reject(broken,"second leaf folded through diagonal");
    broken=pair;broken.indices.back()=999;
    Reject(broken,"invalid second leaf index");

    auto m=quad;
    m.indices={2,0,1,3,1,0,5,7,4,5,4,6};
    Check(DuplicateCard::Prepare(m).FoldedIndexCount(m,identity)==6,"rotated and swapped back faces rejected");
    m=quad;m.indices={0,1,2,1,0,3,0,2,1,3,0,1};
    Check(DuplicateCard::Prepare(m).FoldedIndexCount(m,identity)==6,"shared reversed indices rejected");
    m=quad;m.indices={0,1,2,5,4,6};m.batches[0].indexCount=6;
    Check(DuplicateCard::Prepare(m).FoldedIndexCount(m,identity)==3,"single mirrored triangle rejected");
    m=quad;m.vertices[3].position[2]=m.vertices[7].position[2]=.8f;
    const auto folded=DuplicateCard::Prepare(m);
    Matrix tilt=identity;tilt[9]=4.f;tilt[13]=-2.f;
    Check(folded.FoldedIndexCount(m,identity)==6 && !folded.FoldedIndexCount(m,tilt),
          "nonplanar quad must be classified again for a changed view");
    m=quad;m.vertices[3].position=m.vertices[7].position={-.5f,.25f,.5f};
    Reject(m,"overlapping front triangles");
    m=quad;m.vertices[2].position=m.vertices[6].position={0,0,.5f};
    Reject(m,"degenerate card");
    m=quad;std::swap(m.indices[6],m.indices[7]);Reject(m,"same winding on back");
    m=quad;m.indices={0,1,2,1,0,3,6,5,4,6,5,4};Reject(m,"duplicate of only one face");
    m=quad;m.indices={0,1,2,1,0,3,6,7,4,7,6,5};Reject(m,"different diagonal");
    m=quad;m.indices[11]=999;Reject(m,"foreign vertex");
    m=quad;m.batches[0].firstIndex=1;Reject(m,"shifted batch");
    m=quad;m.batches[0].indexCount=6;Reject(m,"partial batch");
    m=quad;m.batches.push_back({});Reject(m,"multiple materials");
    m=quad;m.vertices[4].uv[0]=-0.f;Reject(m,"UV comparison was not bit exact");
    m=quad;m.vertices[4].position[0]=-.64f;Reject(m,"back face moved");
    m=quad;m.vertices[4].color[1]=.99f;Reject(m,"back tint differs");
    m=quad;m.vertices[4].lightUv[1]=.125f;Reject(m,"light UV differs");
    m=quad;m.vertices[4].color[3]=m.vertices[0].color[3]=.75f;Reject(m,"translucent vertices");
    m=quad;m.vertices[4].uv[1]=m.vertices[0].uv[1]=std::numeric_limits<float>::quiet_NaN();
    Reject(m,"matched nonfinite UVs");
    m=quad;m.vertices[4].color[1]=m.vertices[0].color[1]=std::numeric_limits<float>::quiet_NaN();
    Reject(m,"matched nonfinite tint");
}
