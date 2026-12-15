#include "core/scene/bsp_scene.h"
#include "rw_collision_stream.h"
#include "core/scene/bsp_world_source.h"
#include <algorithm>
#include <limits>
#include <map>
#include <utility>

namespace pal4::portable {
namespace {
using namespace rw;
struct Layout {bool normal,color;unsigned uv;};
Layout SectorLayout(std::uint32_t flags,std::uint32_t vertices,std::uint32_t triangles,std::size_t size){
    unsigned uv=(flags>>16)&255;if(!uv)uv=(flags&0x80)?2:((flags&4)?1:0);
    std::vector<Layout> choices{{bool(flags&0x10),bool(flags&8),uv}};
    for(bool n:{true,false})for(bool c:{true,false})for(unsigned u:{2u,1u,0u})choices.push_back({n,c,u});
    for(const auto& choice:choices){const auto length=44ull+std::uint64_t(vertices)*(12+(choice.normal?4:0)+(choice.color?4:0)+8ull*choice.uv)+std::uint64_t(triangles)*8;if(length==size)return choice;}
    throw std::runtime_error("unsupported BSP sector layout");
}
}
Scene ReadBspScene(std::span<const std::uint8_t> bytes,std::optional<std::span<const std::uint8_t>> config,const std::function<std::optional<Texture>(std::string_view)>& load_texture,const std::function<std::optional<Texture>(std::string_view)>& load_lightmap){
    Input in(bytes);
    Scene result;
    // GameArenaSceneResourceLoader sets these before trying to open the
    // optional configuration; it installs the lightmap pipeline only on success.
    result.saturation={1.f,1.f,1.f};
    result.brightness=0.3f;
    if(config){
        Need(config->size()==16,"invalid BSP lightmap configuration");
        Input settings(*config);
        for(unsigned i=0;i<3;++i)result.saturation[i]=static_cast<float>(settings.Float(i*4));
        result.brightness=static_cast<float>(settings.Float(12));
    }
    const auto root=in.ReadChunk(0,in.Size());Need(root.id==0x0b && root.end==in.Size(),"invalid BSP world");const auto children=in.Children(root);const auto header=First(children,1);Range(header.begin,64,header.end);const auto expected_triangles=in.U32(header.begin+16),flags=in.U32(header.begin+36);Need(expected_triangles>0 && expected_triangles<=1000000,"invalid BSP triangle count");
    const auto materials=ReadMaterials(in,First(children,8));auto uv_bindings=std::make_shared<UvMaterialBindings>();std::uint64_t uv_bytes=0;const auto uv_ids=ReadUvMaterialIds(in,First(children,8),materials,*uv_bindings,uv_bytes);uv_bindings->traversal=uv_ids;Need(!materials.empty(),"BSP material list is empty");
    auto source=std::make_shared<BspWorldSource>();source->format=flags;source->materialCount=static_cast<std::uint32_t>(materials.size());
    const auto expected_vertices=in.U32(header.begin+20),expected_planes=in.U32(header.begin+24),expected_sectors=in.U32(header.begin+28);
    Need(expected_planes<=100000 && expected_sectors>0 && expected_sectors<=100000,"invalid BSP tree counts");
    for(unsigned axis=0;axis<3;++axis){
        source->inverseOrigin[axis]=static_cast<float>(in.Float(header.begin+4+axis*4));
        source->maximum[axis]=static_cast<float>(in.Float(header.begin+40+axis*4));
        source->minimum[axis]=static_cast<float>(in.Float(header.begin+52+axis*4));
        Need(source->minimum[axis]<=source->maximum[axis],"invalid BSP world bounds");
    }
    struct Bind {std::int32_t diffuse,light;std::array<std::uint8_t,4> color;std::array<std::string,8> uv_animations;};std::vector<Bind> bindings;std::map<std::string,std::int32_t> textures;std::uint64_t image_bytes=0;
    auto texture_id=[&](const std::string& name,bool light){if(name.empty())return std::int32_t(-1);Need(bool(load_texture) && name.size()<=255 && name.find_first_of("\\/:")==name.npos && name.find("..") == name.npos,"invalid BSP texture name");std::string key=name;for(auto& c:key)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');if(auto it=textures.find(key);it!=textures.end())return it->second;std::optional<Texture> image;if(light && load_lightmap)image=load_lightmap(name);else image=load_texture(name);if(!image)return std::int32_t(-1);const auto size=std::uint64_t(image->width)*image->height*4;Need(image->width && image->height && image->width<=4096 && image->height<=4096 && image->rgba.size()==size && size<=64ull*1024*1024 && image_bytes+size<=384ull*1024*1024,"invalid BSP texture");image_bytes+=size;Need(result.textures.size()<4096,"too many BSP textures");const auto id=static_cast<std::int32_t>(result.textures.size());result.textures.push_back(std::move(*image));textures.emplace(key,id);return id;};
    for(const auto& m:materials)bindings.push_back({texture_id(m.texture,false),config?texture_id(m.lightmap,true):-1,m.color,m.uv_animations});
    source->texture_names.resize(result.textures.size());
    for(const auto& [name,index]:textures)source->texture_names.at(index)=name;
    result.minimum.fill(std::numeric_limits<float>::infinity());result.maximum.fill(-std::numeric_limits<float>::infinity());std::size_t triangle_total=0;
    struct Pending {Chunk chunk;unsigned depth;std::optional<std::uint32_t> parent;unsigned side;};
    std::vector<Chunk> roots;for(const auto& chunk:children)if(chunk.id==9 || chunk.id==10)roots.push_back(chunk);
    Need(roots.size()==1 && in.U32(header.begin)<=1 && (roots[0].id==9)==bool(in.U32(header.begin)),"invalid BSP root type");
    std::vector<Pending> pending{{roots[0],0,std::nullopt,0}};
    std::uint64_t vertex_total=0,retained_bytes=0;
    while(!pending.empty()){
        const auto item=pending.back();pending.pop_back();const auto& sector=item.chunk;
        Need(item.depth<=256,"BSP sector tree exceeds depth limit");const auto parts=in.Children(sector);const auto data=First(parts,1);
        BspSourceNode node;node.leaf=sector.id==9;node.index=static_cast<std::uint32_t>(node.leaf?source->sectors.size():source->planes.size());
        if(item.parent)source->planes.at(*item.parent).children.at(item.side)=node;else source->root=node;
        if(!node.leaf){
            Range(data.begin,24,data.end);Need(data.end-data.begin==24,"invalid BSP plane structure");
            BspSourcePlane plane;plane.type=in.U32(data.begin);plane.value=static_cast<float>(in.Float(data.begin+4));
            plane.leftValue=static_cast<float>(in.Float(data.begin+16));plane.rightValue=static_cast<float>(in.Float(data.begin+20));
            Need(plane.type==0 || plane.type==4 || plane.type==8,"invalid BSP split axis");
            std::vector<Chunk> branches;for(const auto& part:parts)if(part.id==9 || part.id==10)branches.push_back(part);
            Need(branches.size()==2,"invalid BSP plane children");
            for(unsigned side=0;side<2;++side){const auto leaf=in.U32(data.begin+8+side*4);Need(leaf<=1 && bool(leaf)==(branches[side].id==9),"BSP child type mismatch");}
            source->planes.push_back(plane);Need(source->planes.size()<=expected_planes,"BSP plane count exceeds header");
            pending.push_back({branches[1],item.depth+1,node.index,1});pending.push_back({branches[0],item.depth+1,node.index,0});continue;
        }
        Range(data.begin,44,data.end);const auto base=in.U32(data.begin),triangles=in.U32(data.begin+4),vertices=in.U32(data.begin+8);
        Need(vertices<=65535 && triangles<=65535 && triangle_total+triangles<=expected_triangles,"invalid BSP sector count");
        const auto layout=SectorLayout(flags,vertices,triangles,data.end-data.begin);
        retained_bytes+=data.end-data.begin;Need(retained_bytes+image_bytes<=384ull*1024*1024,"BSP source memory budget exceeded");
        BspSourceSector original;original.materialWindowBase=base;original.firstDraw=static_cast<std::uint32_t>(result.draws.size());
        for(unsigned axis=0;axis<3;++axis){original.minimum[axis]=static_cast<float>(in.Float(data.begin+12+axis*4));original.maximum[axis]=static_cast<float>(in.Float(data.begin+24+axis*4));Need(original.minimum[axis]<=original.maximum[axis],"invalid BSP sector bounds");}
        auto cursor=data.begin+44;original.vertices.reserve(vertices);
        for(unsigned i=0;i<vertices;++i){original.vertices.push_back({static_cast<float>(in.Float(cursor)),static_cast<float>(in.Float(cursor+4)),static_cast<float>(in.Float(cursor+8))});cursor+=12;}
        if(layout.normal && vertices){original.normals.emplace();original.normals->reserve(vertices);for(unsigned i=0;i<vertices;++i){original.normals->push_back({in.U8(cursor),in.U8(cursor+1),in.U8(cursor+2),in.U8(cursor+3)});cursor+=4;}}
        if(layout.color && vertices){original.colors.emplace();original.colors->reserve(vertices);for(unsigned i=0;i<vertices;++i){original.colors->push_back(in.U32(cursor));cursor+=4;}}
        original.uv.resize(layout.uv);
        for(unsigned layer=0;layer<layout.uv;++layer){auto& uv=original.uv[layer];uv.reserve(vertices);for(unsigned i=0;i<vertices;++i){
            // Preserve the original UV0 bit patterns, including unused slots.
            const float u=layer?static_cast<float>(in.Float(cursor)):std::bit_cast<float>(in.U32(cursor));
            const float v=layer?static_cast<float>(in.Float(cursor+4)):std::bit_cast<float>(in.U32(cursor+4));uv.push_back({u,v});cursor+=8;
        }}
        original.triangles.reserve(triangles);
        struct Group {std::uint32_t material;std::vector<std::uint16_t> indices;};std::vector<Group> groups;
        for(unsigned i=0;i<triangles;++i){
            BspSourceTriangle triangle{{in.U16(cursor),in.U16(cursor+2),in.U16(cursor+4)},in.U16(cursor+6)};cursor+=8;
            const auto material=std::uint64_t(base)+triangle.material;
            for(auto index:triangle.vertices)Need(index<vertices,"invalid BSP triangle reference");
            Need(material<bindings.size(),"invalid BSP triangle material");
            original.triangles.push_back(triangle);auto it=std::find_if(groups.begin(),groups.end(),[&](const auto& group){return group.material==material;});
            if(it==groups.end()){groups.push_back({static_cast<std::uint32_t>(material),{}});it=groups.end()-1;}
            it->indices.insert(it->indices.end(),triangle.vertices.begin(),triangle.vertices.end());
        }
        Need(cursor==data.end,"extra BSP sector data");
        for(const auto& part:parts)if(part.id==3)for(const auto& ext:in.Children(part))if(ext.id==0x11d){
            Need(!original.collision,"duplicate BSP sector collision tree");original.collision=ReadCollisionTree(in,ext,triangles);retained_bytes+=ext.end-ext.begin;
        }
        triangle_total+=triangles;vertex_total+=vertices;
        for(const auto& group:groups){
            const auto& material=bindings[group.material];Need(material.light<0 || layout.uv>=2,"lightmapped BSP sector missing UV1");
            Need(result.draws.size()<100000 && result.vertices.size()+group.indices.size()<=3000000 && uv_bytes+retained_bytes+image_bytes+(result.vertices.size()+group.indices.size())*sizeof(Vertex)<=384ull*1024*1024,"BSP scene memory budget exceeded");
            Draw draw{};draw.first=static_cast<std::uint32_t>(result.vertices.size());draw.count=static_cast<std::uint32_t>(group.indices.size());draw.diffuse=material.diffuse;draw.lightmap=material.light;draw.uv_animations=material.uv_animations;
            for(unsigned channel=0;channel<4;++channel)draw.color[channel]=material.color[channel]/255.f;
            for(auto index:group.indices){
                Vertex vertex{};for(unsigned axis=0;axis<3;++axis){vertex.position[axis]=original.vertices[index][axis];result.minimum[axis]=std::min(result.minimum[axis],vertex.position[axis]);result.maximum[axis]=std::max(result.maximum[axis],vertex.position[axis]);}
                if(layout.uv)for(unsigned axis=0;axis<2;++axis)vertex.uv0[axis]=original.uv[0][index][axis];
                if(layout.uv>=2)for(unsigned axis=0;axis<2;++axis)vertex.uv1[axis]=original.uv[1][index][axis];
                const auto rgba=original.colors?original.colors->at(index):0xffffffffu;for(unsigned channel=0;channel<4;++channel)vertex.color[channel]=float((rgba>>(8*channel))&255)/255.f;
                result.vertices.push_back(vertex);
            }
            result.draws.push_back(draw);uv_bindings->draw_materials.push_back(uv_ids.at(group.material));
        }
        original.drawCount=static_cast<std::uint32_t>(result.draws.size())-original.firstDraw;source->sectors.push_back(std::move(original));
        Need(source->sectors.size()<=expected_sectors,"BSP sector count exceeds header");
    }
    Need(triangle_total==expected_triangles && vertex_total==expected_vertices && source->planes.size()==expected_planes && source->sectors.size()==expected_sectors && !result.vertices.empty(),"BSP world counts mismatch");
    result.bsp_source=std::move(source);result.uv_bindings=std::move(uv_bindings);return result;
}
}
