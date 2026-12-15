#pragma once
#include "core/scene/scene.h"
#include <string>
#include <optional>
#include <functional>
#include <memory>
#include <span>

namespace pal4::portable {
struct ActorDffSource;
using Matrix = std::array<float,16>;
// RenderWare-compatible local-then-parent matrix composition used by actor
// frames and their world instance transform.
Matrix MultiplyActorMatrices(const Matrix& local,const Matrix& parent);
struct ActorFrame { std::int32_t parent; Matrix local; };
struct SkinPalette { std::uint32_t frame; Matrix inverse_bind; };
struct SkinInfluence { std::array<std::uint32_t,4> bones; std::array<float,4> weights; };
struct AnimationKey { float time; std::array<float,4> rotation; std::array<float,3> translation; };
struct AnimationTrack { std::uint32_t frame; std::vector<AnimationKey> keys; };
struct AnimationClip {
    std::string name; float duration; std::vector<AnimationTrack> tracks;
    // Immutable original CPK ANM, shared across CPU/game and native consumers.
    // Absent for synthetic/legacy transport clips; never a platform handle.
    std::shared_ptr<const std::vector<std::uint8_t>> original_bytes{};
};
struct ActorAtomicSphere {std::uint32_t frame{};std::array<float,4> sphere{};bool absent{};};
struct ActorAtomicBinding {std::uint32_t geometry{},flags{};};
struct ActorDrawBinding {std::uint32_t atomic{},material_slot{};};
struct ActorUserDataArray {
    std::string name;
    std::uint32_t format{};
    std::vector<std::uint32_t> words;
    std::vector<std::string> strings;
};
struct ActorRenderBindings {
    std::vector<std::array<std::uint8_t,4>> materials;
    std::vector<std::vector<std::uint32_t>> geometry_materials;
    // Original DFF geometry flags; absent in legacy P4AR transports.
    std::vector<std::uint32_t> geometry_flags;
    // Absent in legacy P4AR transports; indices follow geometry/atomic order.
    std::optional<std::vector<std::vector<ActorUserDataArray>>> geometry_user_data;
    std::optional<std::vector<std::uint32_t>> atomic_frames;
    std::vector<ActorAtomicBinding> atomics;
    std::vector<ActorDrawBinding> draws;
    // Original RpMaterial ambient/specular/diffuse, aligned with materials.
    // Absent in legacy P4AR transports; never infer original values from color.
    std::optional<std::vector<std::array<float,3>>> material_surface_properties;
    // Original UV animation slots per unique material, including materials with
    // no visible draw. Geometry material aliases retain the same identity.
    // Absent in legacy/synthetic transports; no dictionary or GPU ownership.
    std::optional<std::vector<std::array<std::string,8>>> material_uv_animations;
};
struct ActorLocalBox {std::array<float,3> maximum{},minimum{};};
struct ActorSphereTrace {
    std::uint32_t frame{};
    Matrix transform{};
    std::array<float,4> local{}, transformed{}, merged{};
    std::array<float,3> delta{};
    float distance{};
    bool has_distance{};
};
class ActorBoundsMath {
public:
    virtual ~ActorBoundsMath() = default;
    virtual Matrix Multiply(const Matrix& a,const Matrix& b) const = 0;
    virtual Matrix Inverse(const Matrix& matrix) const = 0;
    virtual std::array<float,3> TransformPoint(const Matrix& matrix,const std::array<float,3>& point) const = 0;
    virtual float Length(const std::array<float,3>& vector) const = 0;
};
using ActorGeometryVertices=std::vector<std::array<float,3>>;
struct Actor {
    Scene mesh;
    // Immutable original stream and neutral texture bindings; no native handles.
    std::shared_ptr<const ActorDffSource> dff_source;
    // Shadow clumps retain their own frame tree but borrow the main HAnim
    // palette index space. This is a numeric bind-pose snapshot, not ownership
    // of the main actor or a fabricated shadow hierarchy.
    std::optional<std::vector<Matrix>> borrowed_skin_bind_frames;
    std::vector<ActorFrame> frames;
    std::vector<SkinPalette> palettes;
    std::vector<SkinInfluence> influences;
    std::vector<AnimationClip> clips;
    std::function<std::shared_ptr<const AnimationClip>(std::string_view)> clip_loader;
    std::vector<ActorAtomicSphere> atomic_spheres;
    // v1/v2 have no render mapping. Never infer it from draw counts or spheres.
    std::optional<ActorRenderBindings> render_bindings;
    // v4保留所有原geometry顶点，含隐藏/非绘制atomic；不以绘制三角形近似包围盒。
    std::optional<std::vector<ActorGeometryVertices>> bind_vertices;
    // First-morph bind normals aligned with mesh.vertices. Kept out of Scene's
    // transport vertex ABI; absent in old P4AR. Required when geometry NORMALS
    // is consumed by a renderer. Unused entries for non-normal draws are zero.
    std::optional<std::vector<std::array<float,3>>> bind_normals;
};
inline std::size_t ActorSkinFrameCount(const Actor& actor){
    return actor.borrowed_skin_bind_frames?actor.borrowed_skin_bind_frames->size():actor.frames.size();
}
std::optional<std::uint32_t> FindActorHookAtomic(const Actor& actor,std::string_view name);
std::optional<std::uint32_t> FindActorHookFrame(const Actor& actor,std::string_view name);
// Original bind-frame bounds, merged by the shared 667C60 algorithm.
// Version 1 caches lack this metadata and cannot provide a movement radius.
std::optional<std::array<float,4>> ActorBindSphere(const Actor& actor,bool direct=false,
                                                   std::vector<ActorSphereTrace>* trace=nullptr,
                                                   const ActorBoundsMath* math=nullptr);
std::optional<ActorLocalBox> ActorBindBox(const Actor& actor,bool direct=false);
// P4AR is an offline resource transport. It contains no native pointers or
// platform data. Clip -1 samples the DFF bind hierarchy, not an invented pose.
Actor ReadActor(std::istream& stream);
// GameResourceManager::UpdateClumpTransform (666550) replaces the clump root
// with the scene pose. With an external instance matrix, its local root is identity.
// Call at instance setup, never while parsing a reusable original DFF resource.
void PrepareActorInstanceRoot(Actor& actor);
// GameResourceManager_LoadClump 665ECE applies material mode 1 (linear),
// overriding the DFF filter. Keep this at the resource boundary, not the parser.
void PrepareActorTextureFiltering(Actor& actor);
// Game-side 665EE0/667B50 resource preparation; serialized texcoord counts
// are not runtime geometry flags and are removed by the DFF parser first.
void PrepareActorGeometryFlags(Actor& actor);
enum class AnimationTimeMode {loop,clamp};
// Optional frame output uses the same sampled pose as vertices, including blends.
// Matrices are relative to the actor root's parent, before the instance transform.
void SampleActorVertices(const Actor& actor, int clip, float seconds, std::vector<Vertex>& output,AnimationTimeMode mode=AnimationTimeMode::loop,std::vector<Matrix>* frames=nullptr);
void SampleBlendedActorVertices(const Actor& actor,int from,int to,float weight,std::vector<Vertex>& output,std::vector<Matrix>* frames=nullptr);
// 动作可由播放器独立持有；空指针表示绑定姿势。采样期间调用方须保持动作存活。
void SampleActorClipVertices(const Actor& actor,const AnimationClip* clip,float seconds,std::vector<Vertex>& output,AnimationTimeMode mode=AnimationTimeMode::loop,std::vector<Matrix>* frames=nullptr);
void SampleBlendedActorClipVertices(const Actor& actor,const AnimationClip& from,const AnimationClip& to,float weight,std::vector<Vertex>& output,std::vector<Matrix>* frames=nullptr);
void SampleActorClipFrames(const Actor&,const AnimationClip*,float,AnimationTimeMode,std::vector<Matrix>&);
void SampleBlendedActorClipFrames(const Actor&,const AnimationClip&,const AnimationClip&,float,std::vector<Matrix>&);
void SkinActorFrames(const Actor&,std::span<const Matrix>,std::vector<Vertex>&);
class ActorClipLease {
public:
    void Sample(const Actor& actor,int clip,float seconds,std::vector<Vertex>& output,AnimationTimeMode mode=AnimationTimeMode::loop,std::vector<Matrix>* frames=nullptr);
    void SampleFrames(const Actor& actor,int clip,float seconds,std::vector<Matrix>& frames,AnimationTimeMode mode=AnimationTimeMode::loop);
    void Reset() noexcept;
private:
    std::shared_ptr<const AnimationClip> Load(const Actor&,int clip) const;
    const Actor* owner_{};
    int index_{-1};
    std::shared_ptr<const AnimationClip> clip_;
};
}  // namespace pal4::portable
