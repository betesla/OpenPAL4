#include "core/characters/original_actor.h"
#include "core/characters/actor_dff_source.h"
#include "core/effects/image_texture.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <iostream>
using namespace pal4::portable;
std::vector<std::uint8_t> Read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("missing original 462 resource");return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::invalid_argument("usage: actor-mask-original-tests PALActor/462 directory");const std::filesystem::path root(argv[1]);
    auto expected=DecodeOriginalTexture(Read(root/"462_1.dds"),true);unsigned maskReads{};
    auto actor=ReadOriginalActor(Read(root/"462.dff"),[&](std::string_view name){if(name=="462_2")++maskReads;return DecodeOriginalTexture(Read(root/(std::string(name)+".dds")),true);});
    bool found{};for(const auto& binding:actor.dff_source->textures)if(binding.name=="462_1" && binding.mask=="462_2"){found=true;const auto& texture=actor.mesh.textures.at(binding.texture);if(texture.rgba!=expected.rgba || texture.alpha!=expected.alpha || !texture.original_dds)throw std::logic_error("DDS path applied separate mask");}
    // 462_2 is also an independently authored diffuse texture in this DFF;
    // the dictionary loads it once for that material, not as 462_1's mask.
    bool secondDiffuse=false;for(const auto& binding:actor.dff_source->textures)if(binding.name=="462_2" && binding.mask.empty())secondDiffuse=true;
    if(!found||!secondDiffuse||maskReads!=1)throw std::logic_error("original DDS mask or separate diffuse lookup");std::cout<<"original 462 DDS mask argument retained and ignored per SDK\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
