#pragma once
#include "core/characters/actor_playback.h"
#include "core/scene/scene_npc_resource.h"
#include "core/scene/scene_npc_graphics_resume.h"
#include "core/scene/world.h"
#include "core/characters/player_placement.h"
#include <memory>
namespace pal4::portable {
struct ArenaResources;
struct ActorPoseView;
class RenderTexture;
struct ShadowGroundSettings;
struct ShadowProjectionStats;
// Index identifies the actual arena Actor, not an NPC array/GPU slot.
using NpcPoseConsumerFactory=std::function<ActorPoseConsumer(std::size_t,const Actor&)>;
struct SceneNpcState {
    std::string name,resource;
    std::size_t actor{};
    Point3 position{},rotation{};
    std::uint32_t active{},resource_mode{1};
    bool world_attached{},movement_registered{},camera_registered{},geometry_bound{},material_bound{},render_bound{},collision_bound{};
};
class SceneNpcs : public INpcPlacement {
public:
    // The formal renderer supplies a world resource factory. Pose-only factories
    // remain for isolated consumers; supplying both would borrow two producers.
    SceneNpcs(const ArenaResources& arena,ActorMemberReader read,NpcPoseConsumerFactory pose_factory={},
              NpcSceneResourceFactory resource_factory={},std::uint32_t resource_mode=1);
    ~SceneNpcs();
    SceneNpcs(const SceneNpcs&)=delete;
    SceneNpcs& operator=(const SceneNpcs&)=delete;
    bool SetVisible(std::string_view name,bool visible);
    void SetMaterialColor(std::size_t index,std::uint32_t color);
    void LeaveScriptNpc(std::size_t index);
    std::uint32_t FindPlacementNpc(std::string_view name) const override;
    Point3 PlacementNpcPosition(std::uint32_t npc) const override;
    void SetPlacementNpcPosition(std::uint32_t npc,Point3 position) override;
    bool SetPlacementNpcAction(std::uint32_t npc,std::string_view action) override;
    Point3 PlacementNpcRotation(std::uint32_t npc) const override;
    float PlacementNpcBaselineYaw(std::uint32_t npc) const override;
    void SetPlacementNpcRotation(std::uint32_t npc,Point3 rotation) override;
    bool SetPlacementNpcTimedAction(std::uint32_t npc,std::string_view action,float blend) override;
    void CleanupPlacementNpcWeaponEffects(std::uint32_t npc) override;
    bool HasAction(std::size_t index,std::string_view action) const;
    ActorPlayback* Playback(std::size_t index);
    bool CanSuspendGraphics()const noexcept;
    void SuspendGraphics();
    void ResumeGraphics(const NpcPoseConsumerFactory&);
    // Restore imported world entries without replaying game visibility/root
    // events. Candidates commit only after the complete collection validates.
    void ResumeWorldGraphics(const NpcSceneResourceRestoreFactory&);
    // Explicit component-complete batch path. Save global world/Frame state
    // before suspension; these methods do not restore global owner order.
    bool CanSuspendGraphicsWithShadows()const noexcept;
    void SuspendGraphicsWithShadows();
    void ResumeWorldGraphicsWithShadows(const NpcSceneCompleteResourceRestoreFactory&);
    std::unique_ptr<SceneNpcGraphicsResume> PrepareWorldGraphicsWithShadows(const NpcSceneCompleteResourceRestoreFactory&);
    bool CanAbandonGraphics()const noexcept;
    void AbandonGraphics();
    std::size_t GraphicsBindingCount()const noexcept;
    // Actual cached native root when bound; remains readable while retired.
    Matrix Model(std::size_t index)const;
    bool GraphicsSuspended()const noexcept;
    bool UsesPoseConsumer(std::size_t index)const;
    std::size_t PoseConsumerCount()const;
    using InteractionEligibility=std::function<bool(std::size_t,std::size_t)>;
    std::optional<std::size_t> FindInteraction(Point3 position,const InteractionEligibility& eligibility={}) const;
    std::optional<Point3> EffectPosition(std::string_view name) const;
    bool InteractionEnabled(std::size_t index) const;
    std::string_view InteractionScript(std::size_t index) const;
    float InteractionRadius(std::size_t index) const;
    void Advance(float seconds);
    void CleanupWeaponEffects(std::size_t index);
    float MovementRadius(std::size_t index) const;
    void SetMotionPosition(std::size_t index,Point3);
    void SetMotionRotation(std::size_t index,Point3);
    void BindScriptMotion();
    void UnbindScriptMotion() noexcept;
    std::span<const SceneNpcState> States() const;
    // Original manager's case-sensitive name order, with each live active flag
    // read at its turn. Index remains the source catalog/actual owner identity.
    void VisitActive(const std::function<void(std::size_t)>&)const;
    // Read-only canonical prefix; diagnostic callers may not retain it across
    // collection destruction or mutate gameplay through this observation.
    std::span<const std::uint32_t> ResourceWords(std::size_t index)const;
    bool HasShadowResources(std::size_t index)const;
    ActorPoseView BorrowActorPose(std::size_t index)const;
    RenderTexture& ShadowImage(std::size_t index);
    bool RenderShadow(std::size_t index,const ShadowGroundSettings&,ShadowProjectionStats&);
    bool FrustumCollisionAllowed(std::size_t index)const;
    bool Drawable(std::size_t index) const;
    void Sample(std::size_t index,std::vector<Vertex>& output,std::vector<Matrix>* frames=nullptr);
    void SampleFrames(std::size_t index,std::vector<Matrix>& frames);
    void WriteReport(std::ostream& output,bool include_source=true) const;
private:
    friend class SceneNpcGraphicsResume;
    bool CanSuspendGraphicsImpl(bool)const noexcept;
    void SuspendGraphicsImpl(bool);
    void ResumeWorldGraphicsImpl(const NpcSceneResourceRestoreFactory&,const NpcSceneCompleteResourceRestoreFactory&);
    std::unique_ptr<SceneNpcGraphicsResume> PrepareWorldGraphicsImpl(const NpcSceneResourceRestoreFactory&,const NpcSceneCompleteResourceRestoreFactory&);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
