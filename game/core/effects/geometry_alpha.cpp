#include "core/scene/geometry_alpha.h"
#include "core/compat/rw_geometry_plugin.h"
#include <stdexcept>

namespace pal4::portable {
namespace {
// Bounded, read-only view for the existing game classifier. Texture decoding
// and raster-format policy belong to the resource boundary, not this adapter.
class Alpha final : public IRwGeometryPluginRuntime {
    static constexpr std::uint32_t atomic=16,geometry=128,colors=0x1000,slots=0x10000000;
    std::uint32_t flags_;
    std::span<const std::uint32_t> colors_;
    std::span<const GeometryAlphaMaterial> materials_;
    [[noreturn]] static void Unsupported(){throw std::logic_error("unbound geometry alpha operation");}
public:
    Alpha(std::uint32_t flags,std::span<const std::uint32_t> colors,std::span<const GeometryAlphaMaterial> materials)
        :flags_(flags),colors_(colors),materials_(materials){
        if(colors.size()>(slots-Alpha::colors)/4 || materials.size()>1000000)
            throw std::invalid_argument("geometry alpha source exceeds bounded view");
    }
    bool Evaluate(){RwAtomicProcessContext context;(void)RwGeometryPlugin::GetAtomicGeometryMaterial(atomic,context,*this);return context.material_match!=0;}
    std::uint32_t ReadWord(std::uint32_t address) override {
        if(address==atomic+24)return geometry;
        if(address==geometry+8)return flags_;
        if(address==geometry+20)return static_cast<std::uint32_t>(colors_.size());
        if(address==geometry+48)return colors;
        if(address>=colors && address<colors+colors_.size()*4 && address%4==0)return colors_[(address-colors)/4];
        if(address>=slots && (address-slots)/32<materials_.size()){
            const auto index=(address-slots)/32;const auto offset=(address-slots)%32;
            if(offset==0)return materials_[index].texture_alpha?slots+32*index+8:0;
            if(offset==4)return materials_[index].rgba;
            if(offset==8)return slots+32*index+16;
        }
        Unsupported();
    }
    void ForAllMaterials(std::uint32_t object,std::uint32_t callback,RwAtomicProcessContext& context) override {
        if(object!=geometry || callback!=0x65fea0u)Unsupported();
        for(std::uint32_t i=0;i<materials_.size();++i)(void)RwGeometryPlugin::ProcessMaterial(slots+32*i,context,*this);
    }
    std::optional<bool> CompressedTextureHasAlpha(std::uint32_t texture) override {
        if(texture<slots || (texture-slots)%32!=8 || (texture-slots)/32>=materials_.size())Unsupported();
        // Existing native game adapter also supplies a prepared raster result
        // here. For RGBA resources the resource owner supplies its decoded
        // image predicate; no synthetic GPU format or image allocation is used.
        return materials_[(texture-slots)/32].texture_alpha;
    }
    std::int32_t RegisterEnginePlugin(std::uint32_t,std::uint32_t) override {Unsupported();}
    std::int32_t RegisterGeometryPlugin(std::uint32_t,std::uint32_t) override {Unsupported();}
    std::int32_t RegisterGeometryStream(std::uint32_t) override {Unsupported();}
    void WriteWord(std::uint32_t,std::uint32_t) override {Unsupported();}
    void ForAllAtomics(std::uint32_t,std::uint32_t,RwAtomicProcessContext*) override {Unsupported();}
    void ResyncInterpolatedSphere(std::uint32_t) override {Unsupported();}
    std::uint32_t GetObjectTransform(std::uint32_t) override {Unsupported();}
    RwPluginVector3 CalculatePosition(std::uint32_t,std::uint32_t) override {Unsupported();}
    std::uint8_t ReadByte(std::uint32_t) override {Unsupported();}
    std::uint32_t CreateImage(std::uint32_t,std::uint32_t,std::uint32_t) override {Unsupported();}
    void AllocateImagePixels(std::uint32_t) override {Unsupported();}
    void SetImageFromRaster(std::uint32_t,std::uint32_t) override {Unsupported();}
    void DestroyImage(std::uint32_t) override {Unsupported();}
    std::uint32_t DefaultAtomicRenderCallback() override {Unsupported();}
    std::uint32_t AllocateBytes(std::uint32_t) override {Unsupported();}
    void FreeBytes(std::uint32_t) override {Unsupported();}
    void InvokeAtomicRenderCallback(std::uint32_t,std::uint32_t) override {Unsupported();}
};
}
bool OriginalGeometryHasAlpha(std::uint32_t flags,std::span<const std::uint32_t> colors,
    std::span<const GeometryAlphaMaterial> materials){return Alpha(flags,colors,materials).Evaluate();}
}
