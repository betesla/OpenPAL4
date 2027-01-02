#include "core/combat/combat_scene_render.h"
#include "core/session/view_lease.h"

#include "core/scene/scene_renderer.h"
#include "core/effects/scene_render_queue.h"
#include "core/scene/scene_world_renderer.h"
#include "core/combat/combat_actor_resource.h"
#include "core/combat/combat_actor_instance_bounds.h"
#include "core/effects/world_uv_animation.h"
#include "core/scene/arena_source.h"
#include "core/scene/world_manager_scene_initializer.h"
#include "core/scene/world_manager_stage_events.h"
#include "core/extensions/presentation/render_hold.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace pal4::portable {
namespace {
struct FlagGuard final {
    bool& flag;
    explicit FlagGuard(bool& value, const char* error) : flag(value) {
        if (flag) throw std::logic_error(error);
        flag = true;
    }
    ~FlagGuard() { flag = false; }
};

void TraceCombatCamera(const char* phase,const RenderDevice& device,
                       std::uint32_t camera,std::uint32_t state) {
    const char* path=std::getenv("PAL4_COMBAT_CAMERA_TRACE");
    if(!path || !*path)return;
    const auto pose=device.observedCamera();
    std::ofstream out(path,std::ios::app);
    if(!out)return;
    out<<std::setprecision(9)<<"{\"boundary\":\""<<phase<<"\",\"system_phase\":"<<state
       <<",\"camera_token\":"<<camera<<",\"frames_begun\":"<<device.info().framesBegun
       <<",\"viewport\":["<<device.info().width<<','<<device.info().height<<"],\"bound\":"<<(pose?"true":"false");
    if(pose){
        const auto vector=[&](const char* name,const auto& a){out<<",\""<<name<<"\":[";for(std::size_t i=0;i<a.size();++i){if(i)out<<',';out<<a[i];}out<<']';};
        vector("eye",pose->eye);vector("right",pose->right);vector("up",pose->up);vector("at",pose->at);vector("view_window",pose->viewWindow);
        out<<",\"near\":"<<pose->nearPlane<<",\"far\":"<<pose->farPlane;
    }
    out<<"}\n";
}

} // namespace

struct CombatSceneRender::Impl final {
    struct ActorSlot final {
        const Actor* actor{};
        std::shared_ptr<ActorRenderer> renderer;
        ActorRootConsumer root;
        std::unique_ptr<CombatActorResource> resource;
        std::unique_ptr<CombatActorInstanceBounds> bounds;
        std::uint32_t identity{};
        std::uint32_t parent{};
        std::uint64_t generation{}, updated_generation{};
        std::uint64_t activated_at{}, updated_at{};
        SceneRenderQueue* alpha_queue{};
        bool active{}, off_stage_at_update{};
    };
    struct WorldResources final {
        CombatWorldScene* owner{};
        std::optional<RenderCamera> overlay_camera;
        std::unique_ptr<SceneRenderer> world;
        std::vector<std::unique_ptr<SceneRenderer>> environment;
        std::shared_ptr<SceneWorldRenderer> renderer;
        std::vector<SceneWorldLayer> layers;
        std::unique_ptr<WorldUvAnimations> uv;
        std::vector<std::string> layer_kinds;
        std::vector<std::vector<DrawAppearance>> appearance;
        SceneRenderQueue actor_queue,environment_queue;
        std::unique_ptr<SceneRenderer> sky,water;
        std::optional<std::array<float,4>> previous_ambient;
    };

    RenderBackend& backend;
    CombatCameraProvider& camera;
    ICombatSystemFrameServices& phases;
    ActiveWorld active_world;
    CurrentState current_state;
    CameraEffectApply apply_camera_effect;
    std::function<void(std::uint32_t)> actor_activities;
    std::function<ShadowGroundSettings()> shadow_settings;
    bool load_shadows{true};
    VisitStageActors visit_stage_actors;
    std::uint32_t next_identity{0x40000000u};
    std::unordered_map<const Actor*, std::weak_ptr<ActorSlot>> actors;
    std::unordered_map<std::uint32_t, std::shared_ptr<ActorSlot>> active_actors;
    std::unordered_set<std::uint32_t> updated_actors;
    std::uint64_t resource_sequence{};
    std::uint32_t last_world_token{};
    std::unique_ptr<WorldResources> world;
    bool rendering{}, camera_prepared{};

    Impl(RenderBackend& b, CombatCameraProvider& c,
         ICombatSystemFrameServices& p, ActiveWorld w, CurrentState s, CameraEffectApply effect)
        : backend(b), camera(c), phases(p), active_world(std::move(w)),
          current_state(std::move(s)), apply_camera_effect(std::move(effect)) {
        if (!active_world)
            throw std::invalid_argument("Combat scene renderer requires an active-world owner");
        if (!current_state)
            throw std::invalid_argument("Combat scene renderer requires a current-state owner");
    }

    CombatWorldScene& CurrentWorld() const {
        auto* value = active_world();
        if (!value) throw std::logic_error("Combat world scene is not bound");
        return *value;
    }

    std::shared_ptr<ActorSlot> FindActor(const Actor& actor) const {
        const auto found = actors.find(&actor);
        if (found == actors.end())
            throw std::logic_error("Combat actor has no native render owner");
        auto value = found->second.lock();
        if (!value || value->actor != &actor)
            throw std::logic_error("Combat actor native render owner expired");
        return value;
    }

    void Prepare(CombatWorldScene& source) {
        if (world) {
            if (world->owner != &source)
                throw std::logic_error("Combat GPU world is bound to a different scene owner");
            return;
        }
        if (!backend.device().resourceChangesAllowed())
            throw std::logic_error("Combat world GPU preparation requires an idle current device");

        auto candidate = std::make_unique<WorldResources>();
        candidate->owner = &source;
        candidate->world = backend.createScene();
        if (!candidate->world)
            throw std::runtime_error("RenderBackend did not create a Combat world renderer");
        candidate->world->Build(source.World());
        std::vector<WorldUvLayer> uv_layers;
        for(const auto& layer:source.Environment())uv_layers.push_back({layer.kind,&layer.mesh});
        const auto area=std::string(source.Area());
        const auto directory="gamedata\\PALWorld\\CombatWorld\\"+area+"\\";
        candidate->uv=std::make_unique<WorldUvAnimations>(source.World(),uv_layers,[&](std::string_view kind){
            const auto suffix=kind.empty()?std::string():"_"+std::string(kind);
            return source.Source().ReadObjectMember(directory,area+suffix+".uva");
        });

        std::vector<SceneRenderer*> layer_renderers;
        const auto& environment = source.Environment();
        candidate->environment.reserve(environment.size());
        layer_renderers.reserve(environment.size());
        candidate->layers.reserve(environment.size());
        for (const auto& item : environment) {
            auto layer = backend.createScene();
            if (!layer)
                throw std::runtime_error("RenderBackend did not create a Combat environment renderer");
            layer->Build(item.mesh);
            if(item.kind=="sky"){
                if(candidate->sky)throw std::logic_error("Combat world has duplicate sky clumps");
                candidate->sky=std::move(layer);continue;
            }
            if(item.kind=="water"){
                if(candidate->water)throw std::logic_error("Combat world has duplicate water clumps");
                candidate->water=std::move(layer);continue;
            }
            SceneRenderOptions options;
            options.sky = item.kind == "sky";
            options.alpha_queue = &candidate->environment_queue;
            candidate->layers.push_back({{}, std::move(options)});
            candidate->layer_kinds.push_back(item.kind);
            layer_renderers.push_back(layer.get());
            candidate->environment.push_back(std::move(layer));
        }
        candidate->renderer = backend.createSceneWorld(
            *candidate->world, layer_renderers, WorldRenderOrder::back_to_front);
        if (!candidate->renderer)
            throw std::runtime_error("RenderBackend has no original BSP Combat world renderer");
        candidate->previous_ambient=backend.device().ambientLight();
        struct Light final:IWorldManagerInitialLightRuntime {
            RenderDevice& device;explicit Light(RenderDevice& d):device(d){}
            void AddLight(std::uint32_t world,std::array<float,4> color)override{
                if(world!=1u)throw std::invalid_argument("foreign Combat world light");
                std::string error;if(!device.setAmbientLight(color,error))throw std::runtime_error("Combat world light: "+error);
            }
        } light(backend.device());
        WorldManagerSceneInitializer::InitializeLight(1u,light);
        world = std::move(candidate);
    }

    void ValidatePosition(const std::array<float, 3>& position) {
        for (float value : position)
            if (!std::isfinite(value))
                throw std::invalid_argument("Combat actor world position is nonfinite");
    }
};

CombatSceneRender::CombatSceneRender(RenderBackend& backend,
    CombatCameraProvider& camera, ICombatSystemFrameServices& other_phases,
    ActiveWorld active_world, CurrentState current_state, CameraEffectApply apply_camera_effect)
    : impl_(std::make_unique<Impl>(backend, camera, other_phases,
                                   std::move(active_world),
                                   std::move(current_state), std::move(apply_camera_effect))) {}

CombatSceneRender::~CombatSceneRender() {
    if (!impl_) return;
    if(combatViewLease && combatViewLease->owner==&impl_->camera)combatViewLease->owner=nullptr;
    if (impl_->rendering || !impl_->active_actors.empty()) std::terminate();
}

CombatActorRenderConsumers CombatSceneRender::CreateActorRenderConsumers(
    const Actor& actor) {
    auto& state = *impl_;
    if (!state.backend.device().resourceChangesAllowed())
        throw std::logic_error("Combat actor GPU resource creation requires an idle current device");
    if (const auto found = state.actors.find(&actor); found != state.actors.end() &&
        !found->second.expired())
        throw std::logic_error("Combat actor native renderer already exists");
    for (auto it = state.actors.begin(); it != state.actors.end();)
        if (it->second.expired()) it = state.actors.erase(it); else ++it;

    auto renderer = state.backend.createActor();
    if (!renderer)
        throw std::runtime_error("RenderBackend did not create a Combat actor renderer");
    renderer->Build(actor);
    auto slot = std::make_shared<Impl::ActorSlot>();
    slot->actor = &actor;
    slot->renderer = std::shared_ptr<ActorRenderer>(std::move(renderer));
    slot->root = slot->renderer->OriginalRootConsumer();
    if(state.next_identity>0xffffffe0u)throw std::overflow_error("Combat model resource identity exhausted");
    slot->identity=state.next_identity;state.next_identity+=16u;
    slot->resource=std::make_unique<CombatActorResource>(actor,slot->renderer,slot->root,slot->identity);
    slot->bounds=std::make_unique<CombatActorInstanceBounds>(slot->renderer);
    auto animation = slot->renderer->OriginalAnimationConsumer();
    state.actors[&actor] = slot;

    return {
        [slot, animation = std::move(animation)](const ActorPoseEvent& event) {
            return animation(event);
        },
        [slot](const ActorRootEvent& event) { return slot->root(event); },
        [slot](std::uint32_t value) { slot->renderer->SetMaterialColor(value); },
        [slot] {
            if(!slot->active || !slot->alpha_queue)throw std::logic_error("Combat actor alpha queue is not bound");
            slot->renderer->RefreshAlphaBindings();
        },
        [slot](std::array<float,3> value){slot->resource->SetPosition(value);return slot->renderer->BorrowCurrentPose().root;},
        [slot](std::array<float,3> value){slot->resource->SetRotation(value);return slot->renderer->BorrowCurrentPose().root;}
    };
}

void CombatSceneRender::InitializeModelFrame(Actor& actor){
    auto& p=*impl_;if(p.rendering || !p.backend.device().resourceChangesAllowed())
        throw std::logic_error("Combat model frame initialization requires an idle device");
    auto slot=p.FindActor(actor);
    if(!actor.render_bindings)throw std::logic_error("Combat model material mapping unavailable");
    const auto& bindings=*actor.render_bindings;std::optional<std::array<std::uint8_t,4>> color;
    for(const auto& atomic:bindings.atomics){
        if(atomic.geometry>=bindings.geometry_materials.size())throw std::logic_error("Combat model geometry unavailable");
        for(auto index:bindings.geometry_materials[atomic.geometry]){
            if(index>=bindings.materials.size())throw std::logic_error("Combat model material unavailable");
            const auto& current=bindings.materials[index];
            if(color && *color!=current)throw std::logic_error("Combat model initialized materials disagree");
            color=current;
        }
    }
    if(!color)throw std::logic_error("Combat model has no material to initialize");
    std::uint32_t packed{};for(unsigned i=0;i<4;++i)packed|=std::uint32_t((*color)[i])<<(8u*i);
    slot->renderer->SetMaterialColor(packed);
    slot->resource->ResetTransform();
}
void CombatSceneRender::ValidateModel(const Actor& actor)const{(void)impl_->FindActor(actor);}
ActorRenderer& CombatSceneRender::ModelRenderer(Actor& actor){return *impl_->FindActor(actor)->renderer;}
Matrix CombatSceneRender::SetModelScale(Actor& actor,std::array<float,3> scale){
    auto& p=*impl_;if(p.rendering || !p.backend.device().resourceChangesAllowed())
        throw std::logic_error("Combat model scaling requires an idle device");
    const auto slot=p.FindActor(actor);slot->resource->SetScale(scale);return slot->renderer->BorrowCurrentPose().root;
}
void CombatSceneRender::ValidateModelDetached(const Actor& actor)const{
    if(impl_->FindActor(actor)->active)throw std::logic_error("Combat model is still in its scene");
}
void CombatSceneRender::BindActorActivities(std::function<void(std::uint32_t)> value){
    auto& p=*impl_;if(p.rendering || p.actor_activities || !value)throw std::logic_error("Combat actor activities cannot be bound");
    p.actor_activities=std::move(value);
}
void CombatSceneRender::UnbindActorActivities(){
    auto& p=*impl_;if(p.rendering || !p.actor_activities)throw std::logic_error("Combat actor activities cannot be unbound");
    p.actor_activities={};
}
void CombatSceneRender::BindShadowSettings(std::function<ShadowGroundSettings()> value,bool load_shadows){
    auto& p=*impl_;if(p.rendering || p.shadow_settings || !value)throw std::logic_error("Combat shadow settings cannot be bound");
    p.shadow_settings=std::move(value);
    p.load_shadows=load_shadows;
}
void CombatSceneRender::UnbindShadowSettings(){
    auto& p=*impl_;if(p.rendering || !p.shadow_settings)throw std::logic_error("Combat shadow settings cannot be unbound");
    p.shadow_settings={};
    p.load_shadows=true;
}
void CombatSceneRender::BeginStageActorUpdate(){
    auto& p=*impl_;
    if(p.rendering || !p.visit_stage_actors)
        throw std::logic_error("Combat stage snapshot requires an idle bound renderer");
    // ActorManager visits the players and monsters before running tasks.
    // An already-bound reserve can return without a new scene binding.
    for(auto& [actor,slot]:p.active_actors)slot->off_stage_at_update=true;
    p.visit_stage_actors([&](std::uint32_t actor){
        if(auto it=p.active_actors.find(actor);it!=p.active_actors.end())
            it->second->off_stage_at_update=false;
    });
}
void CombatSceneRender::UpdateActorResource(std::uint32_t actor,float elapsed){
    auto& p=*impl_;if(p.rendering || !p.backend.device().resourceChangesAllowed() || !std::isfinite(elapsed) || elapsed<0.f)
        throw std::logic_error("Combat resource update requires an idle device and valid elapsed time");
    const auto found=p.active_actors.find(actor);
    if(found==p.active_actors.end() || !found->second->active || found->second->parent!=actor)
        throw std::logic_error("Combat resource update actor is not active");
    p.updated_actors.erase(actor);found->second->resource->Update(elapsed);
    found->second->updated_generation=found->second->generation;
    found->second->updated_at=++p.resource_sequence;
    p.updated_actors.insert(actor);
}
void CombatSceneRender::UpdateActorResources(float elapsed){
    auto& p=*impl_;
    auto& scene=p.CurrentWorld();scene.VisitRosterModels([&](ICombatSceneModel&,const CombatBoundModelView& view){
        UpdateActorResource(view.parent,elapsed);
    });
}
void CombatSceneRender::UpdateActorBounds(std::uint32_t actor){
    auto& p=*impl_;if(p.rendering || !p.backend.device().resourceChangesAllowed())
        throw std::logic_error("Combat bounds update requires an idle device");
    const auto found=p.active_actors.find(actor);
    if(found==p.active_actors.end() || !found->second->active || found->second->parent!=actor || !found->second->bounds)
        throw std::logic_error("Combat bounds update actor is not active");
    found->second->bounds->Update();
}
void CombatSceneRender::BindStageActors(VisitStageActors visitor){
    auto& p=*impl_;if(p.rendering || p.visit_stage_actors || !visitor)throw std::logic_error("Combat stage actors cannot be bound");
    p.visit_stage_actors=std::move(visitor);
}
void CombatSceneRender::UnbindStageActors(){
    auto& p=*impl_;if(p.rendering || !p.visit_stage_actors)throw std::logic_error("Combat stage actors cannot be unbound");
    p.visit_stage_actors={};
}

void CombatSceneRender::PrepareWorld(CombatWorldScene& scene) {
    impl_->Prepare(scene);
}

void CombatSceneRender::ReleaseWorld(CombatWorldScene& scene) {
    auto& state = *impl_;
    if (state.rendering || !state.active_actors.empty())
        throw std::logic_error("Combat world GPU resources still have active actors or a frame");
    if (!state.world) return;
    if (!state.backend.device().resourceChangesAllowed())
        throw std::logic_error("Combat world GPU release requires an idle current device");
    if (state.world->owner != &scene || scene.ModelCount() != 0)
        throw std::logic_error("Combat world GPU release does not match a detached scene");
    std::string error;
    const auto saved=state.world->previous_ambient;
    if(saved){if(!state.backend.device().setAmbientLight(*saved,error))throw std::runtime_error("Combat ambient restore: "+error);}
    else if(!state.backend.device().clearAmbientLight(error))throw std::runtime_error("Combat ambient retirement: "+error);
    state.world.reset();
}

std::optional<RenderCamera> CombatSceneRender::OverlayCamera() const {
    if(!impl_->world)return std::nullopt;
    return impl_->world->overlay_camera;
}

void CombatSceneRender::PrepareFrameCamera() {
    auto& p = *impl_;
    if(combatViewLease)combatViewLease->owner=nullptr;
    p.camera_prepared = false;
    if (p.rendering || !p.backend.device().resourceChangesAllowed())
        throw std::logic_error("Combat camera preparation requires an idle current device");
    // A late join needs a current pose and bounds, not another animation tick.
    // A continuous stage member missing its update must still fail in World().
    if(p.visit_stage_actors){
        p.visit_stage_actors([&](std::uint32_t actor){
            const auto it=p.active_actors.find(actor);
            if(it!=p.active_actors.end() && it->second->off_stage_at_update &&
               !p.updated_actors.contains(actor)){
                UpdateActorResource(actor,0.f);
                UpdateActorBounds(actor);
            }
        });
    }
    for (const auto& [actor, slot] : p.active_actors) {
        slot->off_stage_at_update=false;
        if (slot->updated_generation != slot->generation) {
            UpdateActorResource(actor, 0.f);
            UpdateActorBounds(actor);
        }
    }
    const auto info = p.backend.device().info();
    if (info.width <= 0 || info.height <= 0)
        throw std::logic_error("Combat camera target has invalid dimensions");
    std::string error;
    if (!p.backend.device().setCamera(
            p.camera.RenderPose(static_cast<float>(info.width) / info.height), error))
        throw std::runtime_error("Combat camera setup failed: " + error);
    TraceCombatCamera("before_effect",p.backend.device(),p.camera.SelectedCamera(),p.current_state());
    if (p.apply_camera_effect) p.apply_camera_effect(p.backend.device());
    if(auto* loan=combatViewLease;loan && p.world && loan->prepare){
        loan->actor=0;
        std::vector<CombatBoundModelView> onstage;
        p.CurrentWorld().VisitRosterModels([&](ICombatSceneModel&,const CombatBoundModelView& v){
            if(!WorldManagerStageEvents::IsLeftStagePosition(v.position))onstage.push_back(v);
        });
        loan->prepare(onstage,static_cast<float>(info.width)/info.height);
        if(loan->actor && p.backend.device().setCamera(loan->camera,error))loan->owner=&p.camera;
    }
    TraceCombatCamera("after_effect",p.backend.device(),p.camera.SelectedCamera(),p.current_state());
    if(p.world)p.world->overlay_camera=p.backend.device().observedCamera();
    p.camera_prepared = true;
}

void CombatSceneRender::UpdateWorldParameters(float elapsed) {
    auto& p=*impl_;
    if(p.rendering || !p.world || p.world->owner!=&p.CurrentWorld())
        throw std::logic_error("Combat world update requires its live idle resource owner");
    p.world->uv->Advance(elapsed);
    p.world->owner->VisitRosterModels([elapsed](ICombatSceneModel&,const CombatBoundModelView& view){if(view.resources)view.resources->AdvanceAttached(elapsed);});
}

void CombatSceneRender::RenderFrame(std::uint32_t state, std::uint32_t frame) {
    auto& p = *impl_;
    FlagGuard guard(p.rendering, "Combat scene frame renderer reentered");
    struct ResetCamera final {
        bool& prepared;
        ~ResetCamera() { prepared = false; }
    } reset{p.camera_prepared};
    if (!frame) throw std::invalid_argument("Combat scene frame token is zero");
    CombatSystemRender::RenderFrame(state, frame, *this);
}

void CombatSceneRender::Render(std::uint32_t frame) {
    RenderFrame(impl_->current_state(), frame);
}

std::optional<ClumpCollisionHit> CombatSceneRender::IntersectActorLine(
    std::uint32_t parent, std::array<float, 3> start,
    std::array<float, 3> end) const {
    if (!parent)
        throw std::invalid_argument("Combat actor collision requires a parent token");
    const auto found = impl_->active_actors.find(parent);
    if (found == impl_->active_actors.end() || !found->second->active ||
        found->second->parent != parent || !found->second->renderer)
        throw std::out_of_range("Combat actor collision token is not active");
    return found->second->renderer->IntersectLine(start, end);
}
bool CombatSceneRender::UsesCameraAndWorld(const CombatCameraProvider& camera,const CombatWorldScene& world) const {
    return &impl_->camera==&camera && impl_->active_world()==&world && impl_->world && impl_->world->owner==&world;
}
bool CombatSceneRender::HasActiveActor(std::uint32_t parent) const noexcept {
    const auto it=impl_->active_actors.find(parent);
    return it!=impl_->active_actors.end() && it->second->active && it->second->parent==parent && bool(it->second->renderer);
}

bool CombatSceneRender::Inactive() { return impl_->phases.Inactive(); }

void CombatSceneRender::World(std::uint32_t frame) {
    auto& p = *impl_;
    if (!frame) throw std::invalid_argument("Combat scene world phase has no frame token");
    auto& scene = p.CurrentWorld();
    if (!p.world || p.world->owner != &scene)
        throw std::logic_error("Combat world GPU resources were not prepared for the active scene");
    if (!p.camera.Active() || !p.camera_prepared)
        throw std::logic_error("CombatCamera pose must be prepared before BeginFrame");
    if(p.visit_stage_actors){
        p.visit_stage_actors([&](std::uint32_t actor){
            if(HasActiveActor(actor) && !p.updated_actors.contains(actor)) {
                const auto& slot=*p.active_actors.at(actor);
                // Presentation-only pause: do not consume another animation or task tick.
                if(presentation::RenderHold::CanReuse(slot.generation,slot.updated_generation,
                                                     slot.activated_at,slot.updated_at))return;
                throw std::logic_error("Combat stage actor resource was not updated before the frame: actor=" +
                    std::to_string(actor) + " generation=" + std::to_string(slot.generation) +
                    " updated_generation=" + std::to_string(slot.updated_generation) +
                    " activated_at=" + std::to_string(slot.activated_at) +
                    " updated_at=" + std::to_string(slot.updated_at) +
                    " updated_count=" + std::to_string(p.updated_actors.size()) +
                    " phase=" + std::to_string(p.current_state()) +
                    " world_token=" + std::to_string(frame) +
                    " last_world_token=" + std::to_string(p.last_world_token));
            }
        });
    }else if(p.updated_actors.size()!=p.active_actors.size())throw std::logic_error("Combat actor resources were not updated before the frame");
    p.updated_actors.clear();
    p.last_world_token=frame;
    auto& actor_queue=p.world->actor_queue;auto& environment_queue=p.world->environment_queue;
    if(!actor_queue.Empty() || !environment_queue.Empty())throw std::logic_error("Combat world queues were not retired");
    struct ClearQueues {SceneRenderQueue& a;SceneRenderQueue& b;~ClearQueues(){a.Clear();b.Clear();}} clear{actor_queue,environment_queue};
    auto& appearances=p.world->appearance;appearances.clear();appearances.reserve(p.world->layers.size());
    for(std::size_t i=0;i<p.world->layers.size();++i){
        appearances.push_back(p.world->uv->Appearance(p.world->layer_kinds[i]));
        p.world->layers[i].appearance=appearances.back();
    }
    const auto world_appearance=p.world->uv->Appearance("");
    // As in ChapterSceneRenderer, the BSP is one-sided. An effect camera
    // can orbit outside the arena; drawing the reverse side of the enclosing
    // wall would hide the whole fight. The backend maps BSP winding.
    SceneRenderOptions world_options;
    world_options.culling=SceneCulling::clockwise;
    p.world->renderer->Render(world_appearance, world_options, p.world->layers);
    scene.VisitRosterModels([&](ICombatSceneModel&,const CombatBoundModelView& view){
        auto slot=p.FindActor(view.actor);
        if(!slot->active || slot->parent!=view.parent || slot->alpha_queue!=&actor_queue)
            throw std::logic_error("Combat actor scene membership differs from its queue owner");
        if(WorldManagerStageEvents::IsLeftStagePosition(view.position))return;
        p.ValidatePosition(view.position);
        std::vector<Matrix> current_pose;view.playback.SampleFrames(current_pose);
        ActorRenderOptions options;options.alpha_queue=&actor_queue;
        (void)slot->resource->RenderBody(p.backend.device(),[&]{
            if(combatViewLease && combatViewLease->owner==&p.camera && combatViewLease->actor==view.parent)
                slot->renderer->Render(combatViewLease->mask,options);
            else slot->renderer->Render({},options);
        });
        if(view.resources)view.resources->RenderAttached(view,current_pose,&actor_queue);
    });
    if(p.world->sky){SceneRenderOptions sky;sky.sky=true;const auto appearance=p.world->uv->Appearance("sky");p.world->sky->Render(appearance,sky);}
    // Original WorldManagerRenderer draws world+112 water as its own clump,
    // after sky and before the two transparent queues are drained.
    if(p.world->water){const auto appearance=p.world->uv->Appearance("water");p.world->water->Render(appearance,{});}
    actor_queue.Flush();environment_queue.Flush();
    scene.VisitRosterModels([](ICombatSceneModel&,const CombatBoundModelView& view){
        if(WorldManagerStageEvents::IsLeftStagePosition(view.position))return;
        if(view.resources)view.resources->RenderAttachedEffects();
    });
    scene.VisitRosterModels([&](ICombatSceneModel&,const CombatBoundModelView& view){
        if(WorldManagerStageEvents::IsLeftStagePosition(view.position))return;
        auto slot=p.FindActor(view.actor);ShadowGroundSettings settings{};
        if(slot->resource->HasShadow()){
            if(!p.shadow_settings)throw std::logic_error("Combat shadow settings owner is not bound");
            settings=p.shadow_settings();
        }
        ShadowProjectionStats stats;(void)slot->resource->RenderComponents(p.backend.device(),settings,stats);
    });
}

void CombatSceneRender::GameObject(std::uint32_t frame) {
    impl_->phases.GameObject(frame);
}

void CombatSceneRender::Actors(std::uint32_t frame) {
    auto& p = *impl_;
    if (!frame) throw std::invalid_argument("Combat actor phase has no frame token");
    if(!p.actor_activities)throw std::logic_error("Combat actor activity owner is not bound");
    p.actor_activities(frame);
}

void CombatSceneRender::Ui(std::uint32_t frame) { impl_->phases.Ui(frame); }
void CombatSceneRender::Console(std::uint32_t frame) { impl_->phases.Console(frame); }
void CombatSceneRender::Debug(std::uint32_t frame) { impl_->phases.Debug(frame); }

void CombatSceneRender::Activate(const CombatBoundModelView& view,
                                  const Scene& world) {
    auto& p = *impl_;
    auto& scene = p.CurrentWorld();
    if (&scene.World() != &world)
        throw std::logic_error("Combat model activation belongs to a foreign world");
    p.Prepare(scene);
    if (!view.parent || p.active_actors.contains(view.parent))
        throw std::logic_error("Combat model GPU activation is duplicate or anonymous");
    auto slot = p.FindActor(view.actor);
    if (slot->active)
        throw std::logic_error("Combat actor renderer is already attached to a parent");
    p.ValidatePosition(view.position);
    slot->resource->BindWorld(p.backend,scene.Source(),view.playback.ModelName(),p.world->renderer,
        {slot->identity+4u,slot->identity+8u,1u},p.load_shadows);
    try{slot->resource->EnableShadow(p.load_shadows);}catch(...){slot->resource->UnbindWorld();throw;}
    // Combat model SetPosition owns root reconstruction through its borrowed
    // native root consumer. Do not apply the same world position again here.
    slot->parent = view.parent;
    slot->alpha_queue = &p.world->actor_queue;
    slot->active = true;
    slot->off_stage_at_update=false;
    try{p.active_actors.emplace(view.parent,slot);}
    catch(...){slot->active=false;slot->alpha_queue=nullptr;slot->parent=0;slot->resource->UnbindWorld();throw;}
    ++slot->generation;
    slot->activated_at=++p.resource_sequence;
    p.updated_actors.erase(view.parent);
}

void CombatSceneRender::Deactivate(const CombatBoundModelView& view,
                                    const Scene& world) {
    auto& p = *impl_;
    auto& scene = p.CurrentWorld();
    if (&scene.World() != &world)
        throw std::logic_error("Combat model deactivation belongs to a foreign world");
    if (p.rendering)
        throw std::logic_error("Combat actor cannot detach during rendering");
    const auto found = p.active_actors.find(view.parent);
    if (found == p.active_actors.end() || found->second->actor != &view.actor)
        throw std::logic_error("Combat model GPU deactivation owner mismatch");
    found->second->resource->UnbindWorld();
    found->second->active = false;
    found->second->alpha_queue = nullptr;
    found->second->parent = 0;
    p.active_actors.erase(found);
    p.updated_actors.erase(view.parent);
}

} // namespace pal4::portable
