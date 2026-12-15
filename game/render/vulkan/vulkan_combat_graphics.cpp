#include "vulkan_combat_graphics.h"
#include "vulkan_combat_screen_catalog.h"
#include "vulkan_backend.h"
#include "vulkan_host.h"
#include "core/combat/graphics_services.h"
#include "core/resources/package.h"
#include "core/combat/combat_camera_provider.h"
#include "core/objects/object_memory.h"
#include "core/resources/game_path.h"
#include <fstream>
#include <stdexcept>
#include <limits>
#include <utility>
namespace pal4::vulkan {
namespace {
// Acquires the actual Vulkan ltMap shader modules used by scene draws. The
// original source profile is checked before a live lease can become ready.
class VulkanCombatMatFx final : public portable::ICombatMatFxSessionServices {
public:
    VulkanCombatMatFx(portable::RenderBackend& backend,portable::CombatCameraProvider& camera,
                      portable::ObjectMemory& memory,std::uint32_t owner,std::filesystem::path gameData)
        :backend_(backend),camera_(camera),memory_(memory),owner_(owner),gameData_(std::move(gameData)){
        if(!owner || owner>std::numeric_limits<std::uint32_t>::max()-68u)
            throw std::invalid_argument("invalid Vulkan combat MatFX owner");
    }
    void PrepareScripts() override {
        if(prepared_ || shaders_)throw std::logic_error("Vulkan MatFX already prepared");prepared_=true;
        if(gameData_.empty())throw std::logic_error("Vulkan MatFX game data root is not configured");
        archive_=std::make_unique<std::ifstream>(portable::ResolveOriginalPath(gameData_/"MatFX.cpk"),std::ios::binary);
        if(!*archive_)throw std::runtime_error("cannot open original MatFX.cpk");
        package_=std::make_unique<portable::PackageReader>(*archive_);
    }
    void ExecuteScript(std::string_view path) override {
        if(!prepared_ || shaders_ || path!=portable::CombatMatFxSession::kOriginalEffectPath)
            throw std::logic_error("invalid Vulkan combat MatFX script request");
        if(!package_)throw std::logic_error("Vulkan MatFX package scope is not open");
        const auto source=package_->Read("Shader\\ltMap.fx",1024u*1024u);
        std::uint64_t fingerprint=14695981039346656037ull;
        for(auto byte:source)fingerprint=(fingerprint^byte)*1099511628211ull;
        if(source.size()!=704u || fingerprint!=0xecfe487641169f14ull)
            throw std::invalid_argument("unsupported original ltMap.fx source profile");
        shaders_=AcquireVulkanMatFxShaders(backend_);
        if(!shaders_)throw std::runtime_error("Vulkan combat ltMap shader lease is unavailable");
    }
    void CleanupScripts() override {
        if(!prepared_)throw std::logic_error("Vulkan MatFX scripts are not prepared");package_.reset();archive_.reset();prepared_=false;
    }
    std::uint32_t SetupCombatCamera(std::uint32_t owner) override {
        if(owner!=owner_ || prepared_ || !EffectReady())throw std::logic_error("Vulkan combat MatFX camera is not ready");
        return camera_.Setup();
    }
    void WriteWord(std::uint32_t address,std::uint32_t value) override {
        if(address!=owner_+68u || value!=0u || prepared_ || !EffectReady())
            throw std::logic_error("invalid Vulkan combat MatFX owner write");
        memory_.WriteDword(address,value);
    }
    bool EffectReady() const noexcept override {return bool(shaders_);}
    void ResetEffect() override {shaders_.reset();}
private:
    portable::RenderBackend& backend_;portable::CombatCameraProvider& camera_;portable::ObjectMemory& memory_;std::uint32_t owner_;std::filesystem::path gameData_;
    bool prepared_{};std::unique_ptr<std::ifstream> archive_;std::unique_ptr<portable::PackageReader> package_;
    std::shared_ptr<void> shaders_;
};
class VulkanCombatGraphics final : public portable::IChapterCombatGraphicsServices {
public:
    VulkanCombatGraphics(Host& host,portable::RenderBackend& backend,std::filesystem::path gameData):host_(host),backend_(backend),gameData_(std::move(gameData)) {
        if(!VulkanBackendOwnsHost(backend_,host_) || !VulkanBackendCamera(backend_))throw std::logic_error("Vulkan combat graphics requires a live camera");
    }
    std::unique_ptr<portable::ICombatScreenCatalog> CreateScreenCatalog(
        portable::ChapterCombatSystemOwner& system,portable::CombatActorManagerIdentity& manager) override {
        auto catalog=std::make_unique<VulkanCombatScreenCatalog>(host_,backend_,system,manager);
        if(!gameData_.empty()){
            const auto vertex=VulkanBackendVertexShader(backend_);
            catalog->SetOldTvResourceRoot(gameData_,vertex,host_.ResolveShaderPath(vertex,"combat_oldtv.frag.spv"));
        }
        return catalog;
    }
    std::unique_ptr<portable::ICombatMatFxSessionServices> CreateMatFx(
        portable::CombatCameraProvider& camera,portable::ObjectMemory& memory,std::uint32_t owner) override {
        return std::make_unique<VulkanCombatMatFx>(backend_,camera,memory,owner,gameData_);
    }
private:
    Host& host_;portable::RenderBackend& backend_;std::filesystem::path gameData_;
};
}
std::unique_ptr<portable::IChapterCombatGraphicsServices> CreateVulkanCombatGraphicsServices(
    Host& host,portable::RenderBackend& backend,const std::filesystem::path& gameData) {
    return std::make_unique<VulkanCombatGraphics>(host,backend,gameData);
}
}
