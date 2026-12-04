#pragma once

#include "render/librw/scene_material_lighting.h"

namespace pal4::graphics {
namespace q01_material_detail {

constexpr char Lower(char value) noexcept{return value>='A'&&value<='Z'?char(value-'A'+'a'):value;}
constexpr bool Equal(std::string_view a,std::string_view b) noexcept{
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(Lower(a[i])!=Lower(b[i]))return false;
    return true;
}
template<std::size_t N>
constexpr bool Contains(const std::string_view (&names)[N],std::string_view value) noexcept{
    for(const auto name:names)if(Equal(value,name))return true;
    return false;
}

} // namespace q01_material_detail

static_assert(q01_material_detail::Equal("Q01","q01"));

// Painted grass, excluding the mossy rock and cliff transition atlases.
constexpr bool ClassifyQ01PaintedGrass(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view grass[]{"s01_1","s01_3","s01_4","s01_5","s01_5b"};
    return Contains(grass,name);
}

// Mixed green soil beside the main turf. Only low growth, on a gentle face
// and near a shared Q01 turf edge; this does not change its terrain material.
constexpr bool ClassifyQ01GrassFringe(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view soil[]{"s01_2","s01_2_1","s01_4_2"};
    return Contains(soil,name);
}

// Only install this profile for world q01, scene Q01. These identifiers are
// diffuse materials in the BSP, Q01_{clip,clipNA,sky,water}.dff and A.dff.
// Q01_MATERIAL_LIGHTING.md records how the families were verified.
constexpr SceneMaterialKind ClassifyQ01Material(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view foliage[]{"cao01","cao02","cao03","cao03_1","s_cs",
        "t02","t02_1","t02_2","t02_3","t02_4","t03","t03_1","t04","t05"};
    constexpr std::string_view terrain[]{"s01_1","s01_2","s01_2_1","s01_2b","s01_3",
        "s01_4","s01_4_2","s01_5","s01_5b","s01_7","s01_8","s01_9","s01_10"};
    constexpr std::string_view stone[]{"s01","s01b","s01_lt1","st"};
    constexpr std::string_view wood[]{"dibangsw","fz01","fz02","qiangbinew","shui1",
        "shui1_01","shui1_1","shui1_2","shui1_3","shui1_4","zengjia","zengjia2"};
    constexpr std::string_view atmosphere[]{"bai","bai_1","baiyun","pb03","pb04","yj01","yun",
        "z1","z2","z3","zengjia3"};
    if(Contains(foliage,name))return SceneMaterialKind::foliage;
    if(Contains(terrain,name))return SceneMaterialKind::terrain;
    if(Contains(stone,name))return SceneMaterialKind::stone;
    if(Contains(wood,name))return SceneMaterialKind::wood;
    if(Contains(atmosphere,name))return SceneMaterialKind::unlit;
    return SceneMaterialKind::automatic;
}

// Only a manifest-bound instance gets this packed material. Do not classify
// mixed prop atlases globally: their original automatic response remains intact.
constexpr bool IsQ01AuditedPropAtlas(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    return Equal(name,"wujian-1") || Equal(name,"wujian-2") || Equal(name,"wujian-3");
}

constexpr bool ClassifyQ01ActorSkin(std::string_view name) noexcept{
    using q01_material_detail::Equal;
    return Equal(name,"101_1") || Equal(name,"101_1.png");
}

constexpr bool ClassifyQ01Canopy(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view canopy[]{"t02","t02_1","t02_2","t02_3","t02_4","t03","t03_1","t04","t05"};
    return Contains(canopy,name);
}

enum class Q01WoodDetailKind { none, cabin, bark, cabin_trim, bark_aligned, cabin_uv, terrain_uv, stone_uv, foliage_uv, prop_uv };

enum class Q01CabinAtlas { roof, wall, trim, none };
inline constexpr std::array<std::string_view,3> kQ01CabinAtlasNames{"fz01","fz02","qiangbinew"};

// Object04rm's texture and lightmap names are also shared by the fire rack,
// timber props and other structures. Only these original Q01 BSP draw groups
// (sectors 15, 18, 24, 35, 38) are the cabin. Refinement keeps their indices.
constexpr Q01CabinAtlas ClassifyQ01CabinAtlas(std::size_t draw,std::string_view diffuse,
                                               std::string_view lightmap) noexcept{
    using q01_material_detail::Equal;
    if(!Equal(lightmap,"Object04rmLightingMap"))return Q01CabinAtlas::none;
    if(diffuse.size()>=4&&Equal(diffuse.substr(diffuse.size()-4),".dds"))diffuse.remove_suffix(4);
    switch(draw){
    case 64:case 66:case 113:case 116:case 145:case 148:case 149:case 217:case 220:case 234:case 237:
        if(Equal(diffuse,kQ01CabinAtlasNames[0]))return Q01CabinAtlas::roof;
        break;
    case 65:case 114:case 115:case 146:case 147:case 218:case 219:case 235:case 236:
        if(Equal(diffuse,kQ01CabinAtlasNames[1]))return Q01CabinAtlas::wall;
        break;
    case 67:case 117:case 150:case 221:case 222:case 238:case 239:
        if(Equal(diffuse,kQ01CabinAtlasNames[2]))return Q01CabinAtlas::trim;
        break;
    default:break;
    }
    return Q01CabinAtlas::none;
}

// Audited Q01 BSP draw bindings. The trunk material is shared by unrelated
// trees; only this connected set of original sector draws belongs to the
// right-hand treehouse. World refinement preserves BSP draw order.
constexpr Q01WoodDetailKind ClassifyQ01WoodDetail(std::size_t draw,std::string_view diffuse,
                                                 std::string_view lightmap) noexcept{
    using q01_material_detail::Equal;
    if(Equal(diffuse,"shui1") && Equal(lightmap,"Object24LightingMap")){
        switch(draw){
        case 393: case 409: case 425: case 444: case 456:return Q01WoodDetailKind::bark;
        default:break;
        }
    }
    if(Equal(lightmap,"Object04rmLightingMap")){
        if(Equal(diffuse,"fz02") || Equal(diffuse,"qiangbinew"))return Q01WoodDetailKind::cabin;
        if(Equal(diffuse,"fz01"))return Q01WoodDetailKind::cabin_trim;
    }
    return Q01WoodDetailKind::none;
}

enum class Q01WindKind { none, canopy, vine };
constexpr Q01WindKind ClassifyQ01Wind(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view branches[]{"t02","t02_1","t02_2","t02_3","t02_4"};
    constexpr std::string_view vines[]{"t03","t03_1"};
    // t04/t05 and s_cs have opaque trunks in the same atlas. Keep them rigid.
    if(Contains(branches,name))return Q01WindKind::canopy;
    if(Contains(vines,name))return Q01WindKind::vine;
    return Q01WindKind::none;
}

enum class Q01RainSurfaceKind { none, soil, stone, outcrop, cabin_roof, cabin_wall };

// Object04rm is the Q01 cabin BSP lightmap group. It still describes the
// original material ownership when realtime rendering does not sample it.
constexpr Q01RainSurfaceKind ClassifyQ01CabinRain(std::string_view diffuse,
                                                  std::string_view lightmap) noexcept{
    using namespace q01_material_detail;
    if(diffuse.size()>=4&&Equal(diffuse.substr(diffuse.size()-4),".dds"))diffuse.remove_suffix(4);
    if(!Equal(lightmap,"Object04rmLightingMap"))return Q01RainSurfaceKind::none;
    if(Equal(diffuse,"fz01"))return Q01RainSurfaceKind::cabin_roof;
    if(Equal(diffuse,"fz02")||Equal(diffuse,"qiangbinew"))return Q01RainSurfaceKind::cabin_wall;
    return Q01RainSurfaceKind::none;
}

constexpr Q01RainSurfaceKind ClassifyQ01RainSurface(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view soil[]{"s01_1","s01_2","s01_2_1","s01_3","s01_4","s01_5","s01_5b"};
    constexpr std::string_view stone[]{"s01","s01b","s01_lt1","st"};
    if(Contains(soil,name))return Q01RainSurfaceKind::soil;
    if(Contains(stone,name))return Q01RainSurfaceKind::stone;
    // These painted rock/grass textures occur on the cabin backdrop. Only
    // their steep faces should pick up the rocky runoff response.
    if(Equal(name,"s01_9")||Equal(name,"s01_10"))return Q01RainSurfaceKind::outcrop;
    return Q01RainSurfaceKind::none;
}

enum class Q01WaterKind { none, surface, waterfall, mist };

constexpr Q01WaterKind ClassifyQ01Water(std::string_view name) noexcept{
    using namespace q01_material_detail;
    if(name.size()>=4&&Equal(name.substr(name.size()-4),".dds"))name.remove_suffix(4);
    constexpr std::string_view waterfall[]{"z1","z2","z3","pb03","pb04"};
    if(Equal(name,"zengjia3"))return Q01WaterKind::surface;
    if(Contains(waterfall,name))return Q01WaterKind::waterfall;
    if(Equal(name,"bai_1"))return Q01WaterKind::mist;
    return Q01WaterKind::none;
}

} // namespace pal4::graphics
