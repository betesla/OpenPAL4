#include "native_scene_resource.h"
#include "native_scene_dff.h"
#include "core/scene/scene_dff_source.h"
#include "core/effects/geometry_queue_order.h"
#include "core/effects/scene_render_queue.h"
#include "core/scene/clump_distance_source.h"
#include "geometry_alpha.h"
#include "core/compat/rw_math_compat.h"
#include "render_state_scope.h"
#include "core/effects/render_profile_detail.h"
#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <stdexcept>

#ifndef PAL4_NATIVE_SCENE_INLINE_STATE
#define PAL4_NATIVE_SCENE_INLINE_STATE 0
#endif

namespace pal4::graphics {
namespace {
enum class NativeMetric : unsigned { callback, snapshots, count };
void NativeMetricAdd(NativeMetric metric,double value){
    using namespace portable::profile;
    static constexpr const char* names[]{"detail.scene.callback", "detail.scene.snapshots"};
    struct Slots {std::uint64_t frame{};std::array<unsigned,static_cast<unsigned>(NativeMetric::count)> indices{};};
    static thread_local Slots slots;
    if(slots.frame!=current.id){slots.frame=current.id;slots.indices.fill(512);}
    auto& index=slots.indices[static_cast<unsigned>(metric)];
    if(index==512){
        if(current.count==current.events.size()){++current.dropped;return;}
        index=current.count++;auto& event=current.events[index];
        const std::string_view name(names[static_cast<unsigned>(metric)]);
        name.copy(event.name.data(),name.size());event.name[name.size()]=0;
        event.start_ms=Now()-current.start_ms;event.depth=0;
    }
    current.events[index].duration_ms+=value;
}
void Check(bool value,const std::string& error){if(!value)throw std::runtime_error(error);}
template<class T>struct Destroy {void operator()(T* p)const{if(p)p->destroy();}};
template<class T>using Owner=std::unique_ptr<T,Destroy<T>>;
struct Node {rw::Atomic* atomic{};std::vector<std::size_t> draws;bool alpha{};std::size_t original_atomic{};rw::Sphere sphere{};};
using MeshState=std::pair<unsigned,Pal4MaterialState>;

class ScopedBarkGeometry {
    rw::Atomic& atomic_;
    rw::Geometry* original_{};
public:
    ScopedBarkGeometry(rw::Atomic& atomic,const SceneBarkGeometryOverride* replacement):atomic_(atomic){
        if(!replacement)return;
        auto* geometry=(*replacement)(atomic);
        Check(geometry && geometry->meshHeader && geometry->meshHeader->numMeshes==1,
              "native environment: invalid bark geometry override");
        original_=atomic.geometry;
        original_->addRef();
        atomic_.setGeometry(geometry,rw::Atomic::SAMEBOUNDINGSPHERE);
    }
    ~ScopedBarkGeometry(){
        if(!original_)return;
        atomic_.setGeometry(original_,rw::Atomic::SAMEBOUNDINGSPHERE);
        original_->destroy();
    }
    ScopedBarkGeometry(const ScopedBarkGeometry&)=delete;
    ScopedBarkGeometry& operator=(const ScopedBarkGeometry&)=delete;
};
#if PAL4_NATIVE_SCENE_INLINE_STATE
// Most environment Atomics have one mesh. Keep its snapshot inline while
// preserving the pre-draw snapshot and order for multi-mesh Atomics.
class MeshStates {
    std::array<MeshState,1> first_{};
    std::vector<MeshState> more_;
    std::size_t size_{};
public:
    void emplace_back(unsigned mesh,const Pal4MaterialState& state){
        if(size_==0)first_[0]={mesh,state};
        else {
            if(size_==1)more_.push_back(first_[0]);
            more_.emplace_back(mesh,state);
        }
        ++size_;
    }
    bool empty()const{return size_==0;}
    const MeshState* begin()const{return size_>1?more_.data():first_.data();}
    const MeshState* end()const{return begin()+size_;}
};
#else
using MeshStates=std::vector<MeshState>;
#endif
}
struct NativeSceneResource::Impl {
    std::vector<Owner<rw::Texture>> textures;
    Owner<rw::Clump> clump;
    std::vector<Node> nodes;
    bool alphaQueue{};
    std::shared_ptr<portable::ClumpDistanceSource> distance;
};
NativeSceneResource::NativeSceneResource(const portable::Scene& source,const std::vector<rw::Texture*>& textures):impl_(std::make_shared<Impl>()){
    Check(bool(source.dff_source),"native environment: original stream absent");
    const auto& original=*source.dff_source;
    Check(original.draws.size()==source.draws.size(),"native environment: appearance mapping count differs");
    auto& owner=*impl_;for(auto* texture:textures){texture->addRef();owner.textures.emplace_back(texture);}
    owner.alphaQueue=original.alpha_queue;
    owner.clump.reset(native_dff::ReadClump(source,textures).release());
    const auto atomics=native_dff::AtomicsInStreamOrder(*owner.clump,original);
    owner.distance=native_dff::BuildDistanceSource(atomics,original);
    const auto& distance=*owner.distance;
    constexpr auto absent=std::numeric_limits<std::size_t>::max();
    for(std::size_t index=0;index<atomics.size();++index){
        auto* atomic=atomics[index];if(!(atomic->object.object.flags&rw::Atomic::RENDER))continue;
        auto* geometry=atomic->geometry;Check(!rw::Skin::get(geometry),"native environment: static Clump contains Skin");
        Check(geometry->meshHeader!=nullptr,"native environment: original BinMesh missing");
        Node node;node.atomic=atomic;node.original_atomic=atomics.size()-1-index;node.draws.assign(geometry->meshHeader->numMeshes,absent);
        const auto& local=distance.atomic_spheres[node.original_atomic];
        const auto world=portable::rw_math::TransformSphere(distance.world_frames[local.frame],distance.world_frame_flags[local.frame],local.sphere);
        node.sphere={{world[0],world[1],world[2]},world[3]};
        const auto* meshes=geometry->meshHeader->getMeshes();
        for(unsigned mesh=0;mesh<node.draws.size();++mesh){
            const auto slot=meshes[mesh].materialIndex;
            Check(slot>=0 && slot<geometry->matList.numMaterials && geometry->matList.materials[slot]==meshes[mesh].material,"native environment: mesh material slot differs");
            for(std::size_t d=0;d<original.draws.size();++d)if(original.draws[d].atomic==index && original.draws[d].material_slot==unsigned(slot)){
                Check(node.draws[mesh]==absent,"native environment: duplicate draw binding");node.draws[mesh]=d;
            }
            Check(node.draws[mesh]!=absent,"native environment: mesh appearance missing");
        }
        node.alpha=GeometryHasOriginalAlpha(*geometry,[&](const rw::Texture* texture){
                const auto found=std::find(textures.begin(),textures.end(),texture);
                Check(found!=textures.end(),"native environment: classification texture not retained");
                return TextureHasOriginalAlpha(source.textures.at(static_cast<std::size_t>(found-textures.begin())));
        });
        owner.nodes.push_back(std::move(node));
    }
    // Original RpClumpAddAtomic prepends; librw streamRead appends.
    std::reverse(owner.nodes.begin(),owner.nodes.end());
}
NativeSceneResource::~NativeSceneResource()=default;
std::size_t NativeSceneResource::AtomicCount()const{return impl_->nodes.size();}
std::size_t NativeSceneResource::AlphaQueueAtomicCount()const{
    return impl_->alphaQueue?std::count_if(impl_->nodes.begin(),impl_->nodes.end(),[](const auto& n){return n.alpha;}):0;
}
std::shared_ptr<const portable::ClumpDistanceSource> NativeSceneResource::DistanceSource()const{return impl_->distance;}
rw::Frame* NativeSceneResource::RegisterSpatialRoot(){auto* root=impl_->clump->getFrame()->root;root->updateObjects();return root;}
std::vector<rw::Frame*> NativeSceneResource::RuntimeFrames()const{
    Check(impl_->clump->lights.isEmpty()&&impl_->clump->cameras.isEmpty(),"environment Frame checkpoint has uncoordinated lights/cameras");
    std::vector<rw::Frame*> frames;
    std::function<void(rw::Frame*)> visit=[&](auto* frame){frames.push_back(frame);for(auto* child=frame->child;child;child=child->next)visit(child);};
    visit(impl_->clump->getFrame()->root);return frames;
}
std::vector<rw::Atomic*> NativeSceneResource::RuntimeAtomics()const{
    std::vector<rw::Atomic*> atomics;FORLIST(link,impl_->clump->atomics)atomics.push_back(rw::Atomic::fromClump(link));return atomics;
}
std::vector<NativeSceneResource::SpatialAtomic> NativeSceneResource::SpatialAtomics()const{
    std::map<rw::Atomic*,std::size_t> indices;
    for(std::size_t i=0;i<impl_->nodes.size();++i)indices.emplace(impl_->nodes[i].atomic,i);
    std::vector<SpatialAtomic> result;
    // Reuse the loaded librw hierarchy/object lists in Frame sync order;
    // Clump list order is a different public enumeration and is not substituted.
    std::function<void(rw::Frame*)> walk=[&](rw::Frame* frame){
        FORLIST(link,frame->objectList){const auto* object=rw::ObjectWithFrame::fromFrame(link);
            if(object->object.type==rw::Atomic::ID){auto* atomic=reinterpret_cast<rw::Atomic*>(const_cast<rw::ObjectWithFrame*>(object));
                if(const auto it=indices.find(atomic);it!=indices.end()){const auto& sphere=impl_->nodes[it->second].sphere;
                    result.push_back({it->second,{sphere.center.x,sphere.center.y,sphere.center.z,sphere.radius}});}}}
        for(auto* child=frame->child;child;child=child->next)walk(child);
    };
    walk(impl_->clump->getFrame());Check(result.size()==impl_->nodes.size(),"native environment: frame traversal lost renderable Atomics");return result;
}
void NativeSceneResource::Render(std::shared_ptr<Pal4Pipeline> pipeline,std::span<const portable::DrawAppearance> appearance,
    const portable::SceneRenderOptions& options,const std::function<Pal4MaterialState(std::size_t)>& material,std::optional<std::size_t> selected){
    const bool detail=portable::profile::active&&portable::profile::render_detail_enabled.load(std::memory_order_relaxed);
    double callbacksMs=0,snapshotsMs=0;
    auto* camera=static_cast<rw::Camera*>(rw::engine->currentCamera);Check(camera!=nullptr,"native environment: active camera missing");
    const auto eye=camera->getFrame()->getLTM()->pos;
    const float cameraPoint[]{eye.x,eye.y,eye.z};
    portable::SceneRenderQueue local;
    auto& queue=options.alpha_queue?*options.alpha_queue:local;
    Check(!selected||*selected<impl_->nodes.size(),"native environment: selected Atomic out of range");
    for(std::size_t i=selected.value_or(0);i<(selected?*selected+1:impl_->nodes.size());++i){
        const auto& node=impl_->nodes[i];
        {
            portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::cull);
            if(camera->frustumTestSphere(&node.sphere)==rw::Camera::SPHEREOUTSIDE)continue;
        }
        auto states=[&]{
        portable::profile::RenderDetailScope timing(portable::profile::RenderDetail::material);
        const auto callbackStart=detail?portable::profile::Now():0;
        const auto game=options.atomic_appearance?options.atomic_appearance(node.original_atomic):std::span<const portable::DrawAppearance>{};
        const auto snapshotStart=detail?portable::profile::Now():0;
        if(detail)callbacksMs+=snapshotStart-callbackStart;
        Check(game.empty() || game.size()==impl_->distance->bindings.draws.size(),"native environment: game appearance count differs");
        MeshStates result;
        for(unsigned mesh=0;mesh<node.draws.size();++mesh){const auto d=node.draws[mesh];
            if(!appearance.empty()&&!appearance[d].visible)continue;
            if(!game.empty()&&!game[d].visible)continue;
            auto state=material(d);if(!game.empty())state.color=game[d].color;
            state.blend=state.blend||state.color[3]<1;result.emplace_back(mesh,state);
        }
        if(detail)snapshotsMs+=portable::profile::Now()-snapshotStart;
        return result;
        }();
        if(states.empty())continue;
        const auto center=node.sphere.center;const float point[]{center.x,center.y,center.z};
        const bool deferred=node.alpha && impl_->alphaQueue;
        const auto distance=deferred||options.submission_observer?portable::OriginalGeometryQueueDistance(point,cameraPoint):0.f;
        // Keep the disabled observer out of every normal deferred command's
        // storage. Only an explicit diagnostic capture owns a sink and key.
        const auto dispatch=[&](auto observer){
            auto submit=[owner=impl_,pipeline,i,states=std::move(states),sky=options.sky,culling=options.culling,observer=std::move(observer)]{
                auto& node=owner->nodes[i];auto* camera=static_cast<rw::Camera*>(rw::engine->currentCamera);
                Check(camera!=nullptr,"native environment: deferred draw outside active camera");
                if(camera->frustumTestSphere(&node.sphere)==rw::Camera::SPHEREOUTSIDE)return;
                observer(node.original_atomic);
                RenderStateScope restore;
                rw::SetRenderState(rw::ZTESTENABLE,1);rw::SetRenderState(rw::ZWRITEENABLE,sky?0:1);
                rw::SetRenderState(rw::CULLMODE,culling==portable::SceneCulling::none?rw::CULLNONE:culling==portable::SceneCulling::clockwise?rw::CULLBACK:rw::CULLFRONT);
                rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);
                rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::GSALPHATEST,0);
                for(const auto& [mesh,state]:states){
                    const ScopedBarkGeometry barkGeometry(*node.atomic,state.q01_bark_geometry);
                    pipeline->Render(*node.atomic,state,mesh);
                    if(!state.q01_leaf_cross_diffuse)continue;
                    // Submit the same small leaf cage with a second physical
                    // orientation around its stem. Do not mutate shared DFF
                    // geometry, material slots, the Frame or the stock queue.
                    auto side=state;
                    side.diffuse=state.q01_leaf_cross_diffuse;
                    side.normal_map=state.q01_leaf_cross_normal;
                    side.q01_leaf_detail=state.q01_leaf_cross_detail;
                    side.q01_leaf_cross_pass=true;
                    side.q01_leaf_cluster*=.86f;
                    pipeline->Render(*node.atomic,side,mesh);
                    if(const auto* lighting=ScopedSceneMaterialLighting::Current();
                       lighting&&lighting->stats&&!ScopedSceneShadowDepth::Current())
                        ++lighting->stats->foliage_crossed;
                }
            };
            if(deferred){
                queue.Enqueue(distance,std::move(submit));
                if(options.submission_observer)options.submission_observer({portable::SceneSubmissionStage::queued,node.original_atomic,distance});
            }else submit();
        };
        if(options.submission_observer)dispatch([sink=options.submission_observer,distance](std::size_t atomic){sink({portable::SceneSubmissionStage::drawn,atomic,distance});});
        else dispatch([](std::size_t){});
    }
    if(!options.alpha_queue)local.Flush();
    if(detail){
        NativeMetricAdd(NativeMetric::callback,callbacksMs);NativeMetricAdd(NativeMetric::snapshots,snapshotsMs);
    }
}
}
