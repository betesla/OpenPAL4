#pragma once
#include "../../app/combat/scene_platform.h"
#include "ui/game/dialog_assets.h"
#include <memory>

namespace Rml {class Context;}
namespace pal4::sdl_game {
// Original yes/no Combat choice; the live scene coordinator supplies selection.
// The choice owner must outlive every borrowed Services() callback.
class RmlCombatChoice final {
public:
    RmlCombatChoice(Rml::Context&,const std::string&,portable::UiReader,std::function<void(bool)> suppressDialog);
    ~RmlCombatChoice();
    CombatSceneUiServices Services();
    bool Visible()const;
    bool Key(std::uint32_t);
    void Draw(float);
    void PointerMove(float,float);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
