#pragma once

#include "core/characters/monster_scene_runtime.h"
#include "core/characters/monster_orientation.h"
#include "core/scene/scene_movement.h"

namespace pal4::portable {

// Process-lifetime source for GridManager +0x58, distinct from object tokens.
// All GridManager producers must share it in construction order.
class ChapterGridIdentifiers final {
public:
    ChapterGridIdentifiers()=default;
    ChapterGridIdentifiers(const ChapterGridIdentifiers&)=delete;
    ChapterGridIdentifiers& operator=(const ChapterGridIdentifiers&)=delete;
    std::uint32_t Next() noexcept {return next_++;}
    [[nodiscard]] std::uint32_t NextValue() const noexcept {return next_;}
private:
    std::uint32_t next_{};
};

// A logical view of the actual manager image and per-instance playback/pose.
// It is not a native RpClump or a process pointer.
class ChapterMonsterIdentities final:public IMonsterActorIdentityDomain {
public:
    explicit ChapterMonsterIdentities(SceneMonsterInstances&,ObjectMemoryLimits limits={});
    ~ChapterMonsterIdentities();
    ObjectMemory& Memory() override;
    MonsterActorIdentity Bind(SceneMonsterHandle,MonsterBehaviorManagerState&) override;
    std::uint32_t Frame(std::uint32_t clump,SceneMonsterHandle) override;
    void Unbind(std::uint32_t manager) override;
    MonsterBehaviorManagerState& Manager(std::uint32_t);
    SceneMonsterHandle Clump(std::uint32_t) const;
    SceneMonsterHandle FrameOwner(std::uint32_t) const;
    ActorPlayback& Playback(std::uint32_t clump);
    Matrix Transform(std::uint32_t frame) const;
    std::size_t Size() const;
    std::uint64_t BindCount() const;
    bool Uses(const SceneMonsterInstances&) const noexcept;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};

// Runtime, package, collision geometry and pursuit services are borrowed and
// must outlive this owner. Tokens and identifiers belong to the host's shared
// identity domain. The render world supplies the original forward line probe;
// wall.dff is not an interchangeable source for this query.
struct ChapterMonsterSceneBindings {
    PackageReader& actor_package;
    const CollisionMesh& collision_mesh;
    IMonsterPursuitSceneServices& scene_services;
    std::function<MonsterSceneActorTokens(SceneMonsterHandle)> tokens;
    ChapterGridIdentifiers& identifiers;
    const Scene& render_world;
    ChapterMonsterIdentities* identity_domain{};
    std::uint64_t scene_generation{};
};

class ChapterMonsterSceneOwner final {
public:
    ChapterMonsterSceneOwner(MonsterSceneRuntime&, const ChapterMonsterSceneBindings&);
    ~ChapterMonsterSceneOwner();
    ChapterMonsterSceneOwner(const ChapterMonsterSceneOwner&)=delete;
    ChapterMonsterSceneOwner& operator=(const ChapterMonsterSceneOwner&)=delete;

    void Close();
    std::uint32_t WorldToken() const;
private:
    MonsterSceneRuntime& runtime_;
    CollisionSurface floor_;
    SceneMovement ground_;
    MonsterOrientationCaches caches_;
    ChapterMonsterIdentities* identities_{};
    std::shared_ptr<bool> world_live_;
    std::uint32_t world_token_{};
    bool bound_{};
};
}
