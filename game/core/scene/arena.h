#pragma once
#include "core/scene/scene_data.h"
#include "core/characters/actor.h"
#include "core/objects/object_collision.h"
#include "core/scene/world.h"
#include <functional>

namespace pal4::portable {
struct ActorDffSource;
struct ArenaDescription {
    std::uint32_t id{}, type{}, earthball{};
    std::string world, scene, title;
    std::vector<std::string> camera_files, environment_files;
    bool object_collision_cache{},event_collision_cache{};
};
struct ArenaActor {
    std::string name, animation;
    Actor actor;
    std::array<float,3> position{}, rotation{};
    float scale{1};
    std::uint32_t state{};
    std::optional<std::uint32_t> gob_type;
    std::optional<ObjectCollisionGeometry> collision;
};
struct ArenaResources {
    ArenaDescription description;
    // Original GameArenaManager +E0: runtime records may use a variant of the physical scene.
    std::string runtime_scene;
    struct Environment {std::string kind;Scene mesh;};
    std::vector<Environment> environment;
    Scene world;
    CollisionMesh collision;
    SceneCatalog catalog;
    std::vector<std::optional<ObjectCollisionGeometry>> event_collisions;
    std::vector<ArenaActor> actors;
    bool monsters_verified_empty{},monster_pursuit_stopped{};
};
using ArenaAssetReader=std::function<std::vector<std::uint8_t>(std::string_view)>;
// An absent member in the original scene package leaves its manager empty.
// Readers must propagate failures for members that are present.
using OptionalSceneMemberReader=std::function<std::optional<std::vector<std::uint8_t>>(std::string_view)>;
ArenaDescription ReadArenaDescription(std::istream& input);
// The original object resolver receives the Actor DFF loaded for this GOB.
// Its owner must verify source/member provenance before reusing those bytes.
ArenaResources LoadArenaResources(std::string_view world,std::string_view scene,const ArenaAssetReader& read,
                                  const std::function<CollisionMesh()>& original_collision={},bool original_events=false,
                                  const std::function<ObjectCollisionGeometry(const SceneGob&,const std::shared_ptr<const ActorDffSource>)>& original_object={},
                                  const std::function<ArenaDescription()>& original_description={},
                                  const std::function<Scene(std::string_view)>& original_environment={},
                                  const std::function<Scene()>& original_world={},
                                  const std::function<Actor(const SceneNpc&)>& original_npc={},
                                  const std::function<Actor(const SceneGob&)>& original_gob={},
                                  const OptionalSceneMemberReader& original_optional_member={},
                                  std::string_view runtime_scene={});
void WriteArenaReport(std::ostream& output,const ArenaResources& arena);
class ScenePathways;
// Nonempty pathway data requires the actual staged, scene-owned grids.
void ValidateArenaGameplaySupport(const ArenaResources& arena,const ScenePathways* pathways=nullptr);
} // namespace pal4::portable
