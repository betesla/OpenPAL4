#pragma once
#include "core/characters/actor.h"
#include <filesystem>
#include <memory>
namespace pal4::portable {
// CPU-owned original HNT name view. It does not own the game singleton/container.
class ShadowHookNames {
public:
    ShadowHookNames();
    ~ShadowHookNames();
    ShadowHookNames(const ShadowHookNames&)=delete;
    ShadowHookNames& operator=(const ShadowHookNames&)=delete;
    // Original successful loads append; missing/empty loads preserve old names.
    bool Load(const std::filesystem::path& originalFile);
    bool Matches(std::string_view name);
    std::size_t Count() const;
    std::size_t LiveLogicalRecords() const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// The actor's atomic and user-data layout must remain stable for this owner's
// lifetime. Geometry flags and the hook-name collection may change.
class ActorShadowFlags {
public:
    ActorShadowFlags(Actor&,ShadowHookNames&);
    ~ActorShadowFlags();
    ActorShadowFlags(const ActorShadowFlags&)=delete;
    ActorShadowFlags& operator=(const ActorShadowFlags&)=delete;
    void Update(bool after);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// Reuses original CameraAtomicUserData callbacks. `after` sets unmatched 0x60;
// it does not restore saved flags. HNT exceptions retain their actual state.
void UpdateActorShadowFlags(Actor&,ShadowHookNames&,bool after);
}
