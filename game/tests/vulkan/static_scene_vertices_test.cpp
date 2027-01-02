#include "../../render/vulkan/static_scene_vertices.h"
#include <stdexcept>

using namespace pal4::vulkan;

namespace {
void Verify(AtomicMesh& mesh,std::size_t expected){
    const auto before=mesh;
    CompactStaticSceneVertices(mesh);
    if(mesh.vertices.size()!=expected || mesh.indices.size()!=before.indices.size() ||
       mesh.batches.size()!=before.batches.size() || mesh.objectToWorld!=before.objectToWorld)
        throw std::runtime_error("static compaction changed layout or missed duplicate vertices");
    for(std::size_t i=0;i<mesh.batches.size();++i){
        const auto& a=before.batches[i];const auto& b=mesh.batches[i];
        if(a.firstIndex!=b.firstIndex || a.indexCount!=b.indexCount || a.color!=b.color)
            throw std::runtime_error("BSP material range changed");
    }
    for(std::size_t i=0;i<mesh.indices.size();++i){
        const auto& original=before.vertices.at(before.indices[i]);
        const auto& current=mesh.vertices.at(mesh.indices[i]);
        if(std::memcmp(&original,&current,sizeof(current))!=0)
            throw std::runtime_error("static corner order or shader inputs changed");
    }
}
}

int main(){
    AtomicMesh mesh;
    mesh.objectToWorld[12]=123.f;
    mesh.vertices.resize(9);
    mesh.vertices[1].position[0]=1;
    mesh.vertices[2].uv[1]=.125f;
    mesh.vertices[3].lightUv[0]=.25f;
    mesh.vertices[4].color[3]=.5f;
    mesh.vertices[5].environmentColor[0]=.75f;
    mesh.vertices[6].uv[0]=std::bit_cast<float>(0x80000000u);
    mesh.vertices[7]=mesh.vertices[2];
    mesh.indices={1,2,0,3,4,5,6,7,8,0,8,1};
    mesh.batches={{0,6,{1,0,0,1}},{6,6,{0,1,0,1}}};
    Verify(mesh,7);
    Verify(mesh,7);

    // DFF material slices borrow a whole geometry but reference only some
    // corners. Preserve both sides of a cutout card, even with split indices.
    AtomicMesh card;
    card.vertices.resize(9);
    card.vertices[2].position[0]=1.f;
    card.vertices[3].position[1]=1.f;
    card.vertices[5]=card.vertices[3];
    card.vertices[6]=card.vertices[2];
    card.vertices[8].uv[0]=.5f;
    card.indices={1,2,3,5,6,7};card.batches={{0,6}};
    Verify(card,3);
    Verify(card,3);

    // Largest merged BSP batch. Exercise the last legal index, including
    // collisions and one duplicate after many distinct vertices.
    AtomicMesh merged;
    merged.vertices.resize(65535);
    for(std::uint32_t i=0;i<merged.vertices.size();++i){
        merged.vertices[i].position[0]=static_cast<float>(i);
        merged.indices.push_back(i);
    }
    merged.batches={{0,65535}};
    Verify(merged,65535);
    merged.vertices.back()=merged.vertices.front();
    Verify(merged,65534);
}
