#include "core/effects/world_material_filtering.h"
#include <iostream>
#include <stdexcept>

namespace {
using namespace pal4::portable;
void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
Scene Materials(){
    Scene scene;scene.textures.resize(3);
    scene.draws={{0,0,0,1,{1,1,1,1}},{0,0,0,1,{1,1,1,1}},{0,0,-1,2,{1,1,1,1}}};
    return scene;
}
}
int main()try{
    using namespace pal4::portable;
    Check(ReadWorldMaterialModes(std::nullopt)==WorldMaterialModes{1,1,1,1,1,1},"original constructor defaults");
    std::array<std::uint8_t,24> bytes{};for(unsigned i=0;i<6;++i)bytes[i*4]=std::uint8_t(i);
    Check(ReadWorldMaterialModes(std::span<const std::uint8_t>(bytes))==WorldMaterialModes{0,1,2,3,4,5},"six original FLR reads/order");
    constexpr std::array filters{TextureFilter::nearest,TextureFilter::linear,TextureFilter::nearest_mipmap_nearest,
        TextureFilter::linear_mipmap_nearest,TextureFilter::nearest_mipmap_linear,TextureFilter::trilinear};
    for(unsigned mode=0;mode<6;++mode){
        auto scene=Materials();PrepareWorldTextureFiltering(scene,mode);
        Check(scene.textures[0].filter==filters[mode],"original mode translation");
        Check(scene.textures[1].filter==TextureFilter::trilinear && scene.textures[2].filter==TextureFilter::trilinear,"lightmap-only texture changed");
        scene.draws[0].diffuse=1;PrepareWorldTextureFiltering(scene,mode);
        Check(scene.textures[1].filter==filters[mode],"shared diffuse/lightmap identity was split");
    }
    auto scene=Materials();scene.textures[0].filter=TextureFilter::nearest;
    PrepareWorldTextureFiltering(scene,6);Check(scene.textures[0].filter==TextureFilter::nearest,"unsupported mode must not override");
    bool rejected=false;try{(void)ReadWorldMaterialModes(std::span<const std::uint8_t>(bytes.data(),20));}catch(const std::runtime_error&){rejected=true;}
    Check(rejected,"truncated FLR accepted");
    rejected=false;scene.draws[0].diffuse=99;try{PrepareWorldTextureFiltering(scene,1);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && scene.textures[0].filter==TextureFilter::nearest,"partial mutation before validation");
    std::cout<<"Shared original FLR/default/mode callbacks, texture identity and validation passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
