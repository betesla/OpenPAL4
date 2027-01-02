#pragma once
#include "interaction_hint.h"
#include "core/scene/native_arena_cache_save_section.h"
#include "core/scene/arena.h"
#include "core/characters/actor_playback.h"
#include "core/scene/minimap_object.h"
#include "core/scene/scene_collision.h"
#include "core/scene/scene_object_resource.h"
#include "core/scene/scene_object_graphics_resume.h"
#include "core/scene/machine_reward_runtime.h"
#include "core/scene/machine_task_owner.h"
#include "core/scene/machine_camera_runtime.h"
#include "core/scene/machine_script_runtime.h"
namespace pal4 { class IGobMachineInventoryRuntime; struct PalActorControlState; }
namespace pal4::portable {
class SceneMinimap;
// Marker clumps also use the base model and its atomic distance plugin.
constexpr bool GobUsesAtomicDistance(std::uint32_t type) noexcept {
    return type==0 || type==2 || type==4 || type==5 || type==6 ||
           type==7 || type==8 || type==9 || type==10;
}
class EffectPlayback;
class MovementSecondaryHelpers;
class LocalFloatPlayerCarrier;
class ISceneEventScripts;
class ISceneClimbMotion;
class ScriptStack;
struct ScriptToken;
class Sound3dServices;
class GameplayCrtRandom;
class Inventory;
class EquipmentInventory;
struct SceneObstacleActor {
    Point3 position;
    float height;
    float radius;
};
struct SceneMachineBindings {
    Inventory& inventory;
    EquipmentInventory& equipment;
    pal4::IGobMachineInventoryRuntime& conditions;
    MachineRewardServices rewards;
    std::function<void(std::uint32_t)> game_event;
    std::function<float(float,float)> random_wait{};
    std::function<void(float)> obstacle_damage{};
    MachineControlServices control{};
    MachineCameraServices camera{};
    MachineQuakeServices quake{};
    MachineScriptServices script{};
    MachineMoveAudioServices move_audio{};
    std::function<void(float,float,float)> obstacle_timed_status{};
    std::function<std::optional<SceneObstacleActor>()> obstacle_actor{};
    std::function<void(Point3,float)> obstacle_force{};
};
struct SceneSoundBindings {
    Sound3dServices& sounds;
    GameplayCrtRandom& random;
    std::function<void()> require_backend;
    std::function<Point3()> camera_position;
    std::function<std::uint32_t()> milliseconds;
    std::function<float(Point3)> magnitude;
    std::function<void(std::size_t,Point3,std::uint32_t)> apply_movement;
    std::function<std::uint32_t(std::size_t,float)> update_clump;
};
using GobMemberReader=std::function<std::optional<std::vector<std::uint8_t>>(std::string_view,std::string_view)>;
struct SceneObjectState {
    std::string name;
    std::uint32_t type{},visible{},active{},marker{},uses{};
    std::optional<std::size_t> actor;
    std::array<float,3> position{},rotation{};float scale{1};
    bool world_attached{},movement_registered{},camera_registered{};
    bool geometry_bound{},material_bound{},render_bound{};
    bool disappearance_requested{};
    bool movement_backend_bound{};std::size_t movement_shapes{};
    bool operator==(const SceneObjectState&)const=default;
};
// 借用当前ArenaResources及小地图。所有脚本修改落在同一可变对象集合。
class SceneObjects {
public:
    // Initial record visibility may start Machine tasks. Supply the real
    // services before construction when loading auto-touch Machines.
    SceneObjects(const ArenaResources& arena,SceneMinimap& minimap,GobMemberReader read,EffectPlayback* effects=nullptr,SceneObjectResourceFactory resources={},std::optional<SceneMachineBindings> machines={});
    ~SceneObjects();
    SceneObjects(const SceneObjects&)=delete;
    SceneObjects& operator=(const SceneObjects&)=delete;
    using CollisionEligibility=std::function<bool(std::size_t object,std::size_t atomic)>;
    void BindMovement(SceneCollision& collision,CollisionEligibility eligibility);
    bool ProbeCameraObstacles(const std::array<float,6>& segment,float& limit,
                              std::array<float,3>& point) const;
    void BindLocalFloats(MovementSecondaryHelpers&,LocalFloatPlayerCarrier&);
    void UnbindLocalFloats();
    const ObjectCollisionGeometry* LocalFloatGeometry(std::uint32_t clump) const;
    std::optional<std::pair<bool,bool>> LocalFloatStatus(std::string_view name) const;
    void BindClimbMotion(ISceneClimbMotion& motion);
    void UnbindClimbMotion();
    void UnbindMovement();
    bool DispatchObstacleCollision(std::uint32_t callback,bool entering);
    bool ApplySavedState(std::string_view name,std::uint32_t type,const pal4::BinaryXmlConfig&);
    std::vector<NativeArenaCacheChild> CaptureSaveChildren() const;
    void ActivateInitialEffects();
    void BindSceneSounds(SceneSoundBindings bindings);
    void SetSceneSoundActivity(bool active);
    void UnbindSceneSounds();
    void BindMachines(SceneMachineBindings);
    bool SetVisible(std::string_view name,bool visible);
    std::uint32_t FindAttachmentGob(std::string_view name) const;
    void RemoveAttachmentGob(std::uint32_t gob);
    void ReleaseAttachmentGob(std::uint32_t gob);
    void SetAttachmentWorld(std::uint32_t gob,bool attached);
    std::shared_ptr<SceneObjectResource> AttachmentResource(std::uint32_t gob) const;
    std::size_t AttachmentActor(std::uint32_t gob) const;
    float AttachmentScale(std::uint32_t gob) const;
    bool AttachmentBorrowed(std::size_t index) const;
    bool IsVisible(std::string_view name) const;
    bool ResetConfiguration(std::string_view name);
    bool SetResearch(std::string_view name,bool enabled);
    void RevealHidden(const PalActorControlState& control,Point3 position,float radius);
    std::optional<std::size_t> FindInteraction(Point3 position,float vertical_radius);
    InteractionHint PreviewInteraction(Point3 position,float vertical_radius,std::uint32_t actor_index) const;
    bool InteractionEnabled(std::size_t index) const;
    bool TakeSavePointRequest() noexcept;
    bool InteractionInRange(std::size_t index,Point3 position,float vertical_radius) const;
    std::int32_t InteractionEvent(std::size_t index) const;
    bool Interact(std::size_t index,ISceneEventScripts& scripts);
    void TouchFromScript(std::string_view name,std::uint32_t player_slot,ISceneEventScripts& scripts);
    bool InteractAt(std::size_t index,ISceneEventScripts& scripts,Point3 actor_position);
    bool StartScriptObjectAction(ScriptToken, std::string_view name, std::string_view clip,
                                 std::int32_t loops, bool wait);
    bool StartScriptObjectMovement(ScriptToken, std::string_view, float duration, Point3 target, bool wait);
    bool SetScriptObjectPosition(std::string_view name,Point3 position);
    bool CancelScriptObjectMovement(ScriptToken);
    bool StartScriptObjectScale(ScriptToken,std::string_view,float target,float duration,bool wait);
    bool CancelScriptObjectScale(ScriptToken);
    bool StartScriptObjectBlend(ScriptToken, std::string_view, float duration, bool wait, bool fade_in);
    bool CancelScriptObjectBlend(ScriptToken);
    void FinishScriptObjectBlends(ScriptStack&);
    void AdvanceScriptObjectActions(ScriptStack&, std::ostream&);
    bool CancelScriptObjectAction(ScriptToken);
    void Advance(float seconds);
    // Original GobAction virtual update endpoint. Scene-wide Advance dispatches
    // this per active Action, then refreshes the complete collision batch.
    void UpdateAction(std::size_t index,float seconds);
    // Retire only graphics. Game objects/playback/messages/collision remain
    // owned here. Save renderer/world checkpoints before suspension. Retrying a
    // partially failed retirement is allowed; all gameplay stays frozen.
    void SuspendGraphics();
    bool CanSuspendGraphics()const noexcept;
    void ResumeGraphics(const SceneObjectResourceRestoreFactory&);
    std::unique_ptr<SceneObjectGraphicsResume> PrepareGraphics(const SceneObjectResourceRestoreFactory&);
    [[nodiscard]] bool GraphicsSuspended()const noexcept;
    std::size_t GraphicsBindingCount()const noexcept;
    // Irrecoverable graphics retirement after notified context loss. Does not
    // synthesize an actor checkpoint or replay animation. CPU owners stay frozen.
    void AbandonGraphics();
    const ActorRuntimeState& GraphicsState(std::size_t object)const;
    std::span<const SceneObjectState> States() const;
    // Snapshot the original marker/research/hide fields from each live GOB.
    std::vector<MinimapObject> DiscoveryObjects() const;
    // Owns Action/Machine playback. BindMachines supplies real task services;
    // merely constructing default playback does not start any task.
    const ActorPlayback* Playback(std::size_t index) const;
    bool Drawable(std::size_t index) const;
    Matrix Model(std::size_t index) const;
    void Sample(std::size_t index,std::vector<Vertex>& vertices,std::vector<Matrix>* frames=nullptr);
    void SampleFrames(std::size_t index,std::vector<Matrix>& frames);
    void WriteReport(std::ostream& output) const;
    void WriteObstacleSample(std::ostream& output,std::string_view name) const;
private:
    std::optional<std::size_t> QueryInteraction(Point3 position,float radius,bool preview) const;
    friend class SceneObjectGraphicsResume;
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
