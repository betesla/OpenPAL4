#pragma once
#include "core/scene/arena.h"
#include "core/resources/original_database.h"
#include "core/base/fog_config.h"
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <optional>
namespace pal4::portable {
class OriginalAnimationStore;
class ShadowHookNames;
struct ActorDffSource;
struct OriginalAnimationCatalog {
    std::vector<std::string> names;
    std::shared_ptr<OriginalAnimationStore> store;
};
struct OriginalSceneArchivePresence {
    bool intri_collision{};
    bool scene_minimap{};
    bool world_minimap{};
};
// 单参数构造只允许原始 CPK；多参数构造供旧开发探针读取转换数据。
class ArenaSource {
public:
    explicit ArenaSource(std::filesystem::path game_data);
    ArenaSource(std::filesystem::path game_data,std::filesystem::path cache,ArenaAssetReader development_assets={});
    ~ArenaSource();
    ArenaSource(const ArenaSource&)=delete;
    ArenaSource& operator=(const ArenaSource&)=delete;
    CollisionMesh ReadOriginalCollision(std::string_view world,std::string_view scene);
    // Checks auxiliary scene members through the already-mounted original archives.
    // The floor and world BSP must exist; this query never constructs another reader.
    OriginalSceneArchivePresence ReadOriginalSceneArchivePresence(std::string_view world,std::string_view scene) const;
    ArenaDescription ReadOriginalDescription(std::string_view world,std::string_view scene,std::span<const OriginalSceneDefinition> scenes,std::string_view physical_scene={});
    Scene ReadOriginalEnvironment(std::string_view world,std::string_view scene,std::string_view kind);
    Scene ReadOriginalWorld(std::string_view world,std::string_view scene);
    std::optional<pal4::FogConfigState> ReadOriginalFogConfig(std::string_view world,std::string_view scene);
    Actor ReadOriginalActorResource(std::string_view directory,std::string_view model,std::string_view variant={},bool lazy_animations=false);
    // Reuse only bytes loaded for this canonical member by this source; otherwise read the requested CPK member.
    ObjectCollisionGeometry ReadOriginalObjectCollision(const SceneGob& gob,
        const std::shared_ptr<const ActorDffSource>& actor_dff_source);
    // Shadow DFF owns its textures and keeps original sampler/geometry flags.
    // Bind its skin to the supplied main pose only after exact hierarchy validation.
    std::optional<Actor> ReadOriginalShadowActorResource(std::string_view directory,std::string_view model,const Actor& main);
    std::shared_ptr<ShadowHookNames> ReadOriginalShadowHookNames();
    OriginalAnimationCatalog OpenOriginalAnimations(std::string_view directory,std::string_view model);
    std::vector<std::uint8_t> Read(std::string_view member);
    std::optional<std::vector<std::uint8_t>> ReadSceneMember(std::string_view member);
    // Original loader uses gamedata/PALWorld/sequence.xml, outside world CPKs.
    // Absence is a real disabled sequence, distinct from an unbound decoder.
    std::optional<std::vector<std::uint8_t>> ReadOriginalWorldSequence();
    std::optional<std::vector<std::uint8_t>> ReadObjectMember(std::string_view directory,std::string_view member);
    // Original CPK texture decoding for resource-loader composition. Returns
    // platform-neutral pixels; no native texture or device ownership escapes.
    Texture ReadOriginalTexture(std::string_view directory,std::string_view name);
    // 释放场景包及未被延迟动画持有的资源包；后续读取时按需重新打开。
    std::size_t ReleaseUnusedArchives();
    void WriteReport(std::ostream& output) const;
private:
    OriginalAnimationCatalog CreateOriginalAnimations(std::string_view directory,std::vector<std::uint32_t> hierarchy);
    std::optional<Texture> TryReadOriginalTexture(std::string_view directory,std::string_view name);
    struct Impl;std::shared_ptr<Impl> impl_;
};
}
