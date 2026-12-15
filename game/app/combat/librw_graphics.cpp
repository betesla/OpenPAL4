#include "librw_graphics.h"
#include "core/combat/graphics_services.h"
#include "core/effects/render_backend.h"
#include "render/librw/librw_device.h"
#include "render/librw/librw_combat_screen_catalog.h"
#include "render/librw/librw_combat_matfx.h"
#include <stdexcept>

namespace pal4::sdl_game {
namespace {
class LibrwCombatGraphics final:public portable::IChapterCombatGraphicsServices {
public:
    explicit LibrwCombatGraphics(portable::RenderBackend& backend):backend_(backend){}
    std::unique_ptr<portable::ICombatScreenCatalog> CreateScreenCatalog(
        portable::ChapterCombatSystemOwner& system,portable::CombatActorManagerIdentity& manager)override {
        auto* device=dynamic_cast<graphics::LibrwDevice*>(&backend_.device());
        if(!device)throw std::logic_error("librw Combat screen catalog requires its live GL device");
        return std::make_unique<graphics::LibrwCombatScreenCatalog>(system,manager,*device);
    }
    std::unique_ptr<portable::ICombatMatFxSessionServices> CreateMatFx(
        portable::CombatCameraProvider& camera,portable::ObjectMemory& memory,std::uint32_t owner)override {
        return std::make_unique<graphics::LibrwCombatMatFxServices>(backend_,camera,memory,owner);
    }
private:portable::RenderBackend& backend_;
};
}
std::unique_ptr<portable::IChapterCombatGraphicsServices> CreateLibrwCombatGraphicsServices(portable::RenderBackend& backend) {
    return std::make_unique<LibrwCombatGraphics>(backend);
}
}
