#pragma once
#include <span>

namespace pal4::graphics {
// Some rigid DFF sheets author both windings as consecutive triangles,
// duplicating positions for opposite normals. Check the whole part at load
// time: culling a partly paired mesh can remove a visible single-sided leaf.
template<class Triangle, class Position>
bool HasPairedFaces(std::span<const Triangle> faces, std::span<const Position> positions) noexcept {
    if(faces.empty() || faces.size()%2)return false;
    const auto same=[&](std::size_t i,std::size_t j){
        if(i>=positions.size() || j>=positions.size())return false;
        const auto& a=positions[i];
        const auto& b=positions[j];
        return a.x==b.x && a.y==b.y && a.z==b.z;
    };
    for(std::size_t i=0;i<faces.size();i+=2){
        const auto& a=faces[i];
        const auto& b=faces[i+1];
        if(a.matId!=b.matId || same(a.v[0],a.v[1]) || same(a.v[1],a.v[2]) || same(a.v[2],a.v[0]))
            return false;
        unsigned j=0;
        while(j<3 && !same(a.v[0],b.v[j]))++j;
        if(j==3 || !same(a.v[1],b.v[(j+2)%3]) || !same(a.v[2],b.v[(j+1)%3]))return false;
    }
    return true;
}
}
