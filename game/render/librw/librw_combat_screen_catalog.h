#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <functional>
#include "core/combat/graphics_services.h"

namespace rw {struct Camera;struct Raster;struct RGBA;}
namespace pal4::portable {class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class RenderDevice;}
namespace pal4::graphics {
class LibrwDevice;
struct CombatScreenDeviceBindings {
    portable::RenderDevice& device;
    std::function<rw::Camera*()> camera;
    std::function<rw::Raster*(int,int,unsigned)> create_raster;
    std::function<void(rw::Camera*,const rw::RGBA&,unsigned)> clear_camera;
    std::function<void()> color_retired;
    std::function<bool(std::uint32_t,std::uint32_t)> test_handler;
    std::function<void(std::uint32_t)> activate_handler;
    std::function<void(std::uint32_t)> shutdown_handler;
};
// Owns the original manager's cold catalog and its capture camera. The manager,
// device and its active graphics context must outlive this owner. Effect activation is
// rejected until its actual portable shader/render implementation is bound.
class LibrwCombatScreenCatalog final : public portable::ICombatScreenCatalog {
public:
    LibrwCombatScreenCatalog(portable::ChapterCombatSystemOwner&,
        portable::CombatActorManagerIdentity&,LibrwDevice&);
    LibrwCombatScreenCatalog(portable::ChapterCombatSystemOwner&,
        portable::CombatActorManagerIdentity&,CombatScreenDeviceBindings);
    ~LibrwCombatScreenCatalog() override;
    LibrwCombatScreenCatalog(const LibrwCombatScreenCatalog&)=delete;
    LibrwCombatScreenCatalog& operator=(const LibrwCombatScreenCatalog&)=delete;
    void Initialize() override;
    void Close() override;
    void HandleScript(std::int32_t key) override;
    [[nodiscard]] std::size_t HandlerCount() const noexcept override;
    [[nodiscard]] std::uint32_t HandlerToken(std::uint32_t key) const override;
    [[nodiscard]] bool Initialized() const noexcept override;
    [[nodiscard]] std::int32_t ActiveKey() const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
