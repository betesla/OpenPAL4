#pragma once
#include "core/effects/portable_shadow_light.h"
#include "actor_root.h"
namespace pal4::graphics {
// Internal identity check; never accepts a numeric snapshot as ownership proof.
rw::Frame* LibrwShadowLightFrame(const portable::ShadowLight&,const std::shared_ptr<ActorRoot>&);
std::unique_ptr<portable::ShadowLight> CreateLibrwShadowLight(std::shared_ptr<ActorRoot>);
}
