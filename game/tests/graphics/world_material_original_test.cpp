#include "core/scene/arena_source.h"
#include "core/effects/world_material_filtering.h"
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace pal4::portable;
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void Verify(const Scene& scene,std::uint32_t mode,std::ostream& output){
    constexpr std::array filters{TextureFilter::nearest,TextureFilter::linear,TextureFilter::nearest_mipmap_nearest,
        TextureFilter::linear_mipmap_nearest,TextureFilter::nearest_mipmap_linear,TextureFilter::trilinear};
    Check(mode<6,"original-resource fixture has an unsupported mode");
    std::set<std::int32_t> diffuse,light;
    for(const auto& draw:scene.draws){if(draw.diffuse>=0)diffuse.insert(draw.diffuse);if(draw.lightmap>=0)light.insert(draw.lightmap);}
    for(auto i:diffuse)Check(scene.textures.at(i).filter==filters[mode],"original diffuse did not receive FLR mode");
    for(auto i:light)if(!diffuse.contains(i))Check(scene.textures.at(i).filter==TextureFilter::trilinear,"independent original lightmap mode overwritten");
    output<<"{\"mode\":"<<mode<<",\"draws\":"<<scene.draws.size()<<",\"diffuse_textures\":"<<diffuse.size()<<",\"lightmap_textures\":"<<light.size()<<'}';
}
}
int main(int argc,char** argv)try{
    Check(argc==3,"usage: world-material-original original-gamedata report.json");
    ArenaSource source(argv[1]);std::ofstream output(argv[2]);Check(bool(output),"open original material report");output<<"[";
    bool first=true;
    for(const auto* scene:{"Q01","N01"}){
        if(!first)output<<',';first=false;
        const std::string directory="gamedata\\PALWorld\\Q01\\"+std::string(scene)+"\\";
        const auto bytes=source.ReadObjectMember(directory,"world.flr");
        const auto modes=ReadWorldMaterialModes(bytes?std::optional<std::span<const std::uint8_t>>(*bytes):std::nullopt);
        output<<"{\"world\":\"Q01\",\"scene\":\""<<scene<<"\",\"flr_present\":"<<(bytes?"true":"false")<<",\"world_materials\":";
        Verify(source.ReadOriginalWorld("Q01",scene),modes[0],output);output<<",\"environment\":[";bool first_layer=true;
        for(const auto* kind:{"trans","clip","clipNA","sky"}){
            if(!source.ReadObjectMember(directory,std::string(scene)+"_"+kind+".dff"))continue;
            if(!first_layer)output<<',';first_layer=false;output<<"{\"kind\":\""<<kind<<"\",\"materials\":";
            Verify(source.ReadOriginalEnvironment("Q01",scene,kind),modes[std::string_view(kind)=="trans"?1:std::string_view(kind)=="clip"?2:std::string_view(kind)=="clipNA"?3:5],output);output<<'}';
        }
        output<<"]}";
    }
    output<<"]\n";std::cout<<"Q01/N01 original CPK material consumers and independent lightmaps passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
