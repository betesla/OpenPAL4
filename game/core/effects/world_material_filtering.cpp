#include "core/effects/world_material_filtering.h"
#include "core/scene/game_world_material_params.h"
#include "core/compat/rw_material_flags.h"
#include <limits>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
class Parameters final:public IGameWorldMaterialRuntime {
    std::optional<std::span<const std::uint8_t>> bytes_;
    std::size_t position_{};
public:
    explicit Parameters(std::optional<std::span<const std::uint8_t>> bytes):bytes_(bytes){}
    std::string ReadText(std::uint32_t address) override {
        Require(address==1,"foreign material parameter path");return {};
    }
    std::uint32_t OpenDataStream(std::uint32_t kind,std::uint32_t mode,std::string_view path) override {
        Require(kind==2 && mode==1 && path=="world.flr","invalid material parameter stream");return bytes_?1u:0u;
    }
    void ReadData(std::uint32_t stream,GameWorldObjectState& state,std::uint32_t word,std::uint32_t size) override {
        Require(stream==1 && bytes_ && size==4 && word<state.words.size() && position_+4<=bytes_->size(),"truncated world.flr material modes");
        std::uint32_t value{};for(unsigned i=0;i<4;++i)value|=std::uint32_t((*bytes_)[position_++])<<(i*8);
        state.words[word]=value;
    }
    std::uint32_t CloseDataStream(std::uint32_t stream,std::uint32_t flags) override {
        Require(stream==1 && flags==0 && bytes_.has_value(),"invalid material parameter close");return 1;
    }
};
class Materials final:public IRwMaterialFlagsRuntime {
    Scene& scene_;
    static constexpr std::uint32_t texture_base=0x10000000u;
public:
    explicit Materials(Scene& scene):scene_(scene){
        Require(scene.draws.size()<texture_base && scene.textures.size()<(std::numeric_limits<std::uint32_t>::max()-texture_base)/256,"material filter handle range exceeded");
        for(const auto& draw:scene.draws)Require(draw.diffuse>=-1 && (draw.diffuse<0 || std::size_t(draw.diffuse)<scene.textures.size()),"invalid diffuse material reference");
    }
    std::uint32_t ForAllAtomics(std::uint32_t,RwAtomicFlagsCallback,std::uint32_t) override {
        throw std::logic_error("flattened scene material adapter does not traverse clump geometry");
    }
    std::uint32_t ForAllWorldMaterials(std::uint32_t world,RwMaterialFlagsCallback callback,std::uint32_t mode) override {
        Require(world==1,"foreign scene material owner");
        for(std::uint32_t i=0;i<scene_.draws.size();++i)(void)callback(i+1,mode,*this);
        return world;
    }
    std::uint32_t ReadWord(std::uint32_t material) override {
        Require(material>0 && material<=scene_.draws.size(),"foreign material handle");
        const auto texture=scene_.draws[material-1].diffuse;
        return texture<0?0:texture_base+std::uint32_t(texture)*256;
    }
    void WriteByte(std::uint32_t address,std::uint8_t mode) override {
        Require(address>=texture_base+80 && (address-texture_base)%256==80,"foreign texture filter field");
        const auto index=(address-texture_base)/256;Require(index<scene_.textures.size() && mode>=1 && mode<=6,"invalid texture filter value");
        constexpr std::array filters{TextureFilter::nearest,TextureFilter::linear,TextureFilter::nearest_mipmap_nearest,
            TextureFilter::linear_mipmap_nearest,TextureFilter::nearest_mipmap_linear,TextureFilter::trilinear};
        scene_.textures[index].filter=filters[mode-1];
    }
};
}
WorldMaterialModes ReadWorldMaterialModes(std::optional<std::span<const std::uint8_t>> bytes){
    GameWorldObjectState state;GameWorldObject::InitializeMaterialModes(state);
    // Local logical path view; no process address is cast or allocated.
    state.words[1]=1;Parameters runtime(bytes);(void)GameWorldMaterialParams::Load(state,runtime);
    WorldMaterialModes result;for(std::size_t i=0;i<result.size();++i)result[i]=state.words[GameWorldObject::kMaterialModeWords[i]];
    return result;
}
void PrepareWorldTextureFiltering(Scene& scene,std::uint32_t mode){
    Materials materials(scene);(void)RwMaterialFlags::SetWorld(1,mode,materials);
}
}
