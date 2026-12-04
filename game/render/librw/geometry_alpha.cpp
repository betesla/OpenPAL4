#include "geometry_alpha.h"
#include "core/scene/geometry_alpha.h"
#include "core/scene/scene.h"
#include "core/resources/texture_blocks.h"
#include <rw.h>
#include <vector>

namespace pal4::graphics {
bool TextureHasOriginalAlpha(const portable::Texture& texture){
    return texture.alpha||(texture.blocks&&texture.blocks->compression!=portable::BlockCompression::bc1);
}
bool GeometryHasOriginalAlpha(const rw::Geometry& geometry,const std::function<bool(const rw::Texture*)>& texture_alpha){
    std::vector<std::uint32_t> colors;
    if(geometry.flags&rw::Geometry::PRELIT)for(int v=0;v<geometry.numVertices;++v){const auto c=geometry.colors[v];
        colors.push_back(c.red|(std::uint32_t(c.green)<<8)|(std::uint32_t(c.blue)<<16)|(std::uint32_t(c.alpha)<<24));}
    std::vector<portable::GeometryAlphaMaterial> materials;
    for(int i=0;i<geometry.matList.numMaterials;++i){const auto* material=geometry.matList.materials[i];const auto c=material->color;
        portable::GeometryAlphaMaterial facts{c.red|(std::uint32_t(c.green)<<8)|(std::uint32_t(c.blue)<<16)|(std::uint32_t(c.alpha)<<24),{}};
        if(material->texture)facts.texture_alpha=texture_alpha(material->texture);
        materials.push_back(facts);
    }
    return portable::OriginalGeometryHasAlpha(geometry.flags,colors,materials);
}
}
