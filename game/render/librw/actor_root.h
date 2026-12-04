#pragma once
#include <memory>
namespace rw {struct Frame;}
namespace pal4::graphics {
// Shared by the real GPU batch frames and its shadow light. A retired renderer
// invalidates consumers while native parent storage survives until last release.
struct ActorRoot {
    rw::Frame* frame{};
    bool active{true};
    bool lightOwned{};
    ActorRoot();
    ~ActorRoot();
    ActorRoot(const ActorRoot&)=delete;
    ActorRoot& operator=(const ActorRoot&)=delete;
};
}
