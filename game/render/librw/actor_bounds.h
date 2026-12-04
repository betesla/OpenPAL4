#pragma once
#include "core/characters/actor_renderer.h"
namespace rw {struct Atomic;struct Frame;}
namespace pal4::graphics {
portable::ActorResourceBounds CalculateLibrwActorBounds(std::span<rw::Atomic* const>,rw::Frame&);
portable::ActorLocalBox CalculateLibrwActorBox(std::span<rw::Atomic* const>,rw::Frame&,std::uint32_t mode);
std::array<float,4> CalculateLibrwActorSphere(std::span<rw::Atomic* const>,rw::Frame&,std::uint32_t mode);
}
