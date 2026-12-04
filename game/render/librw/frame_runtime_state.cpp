#include "frame_runtime_state.h"
#include "render/librw/librw_device.h"
#include "render/librw/librw_scene_renderer.h"
#include "render/librw/librw_actor_renderer.h"
#include "actor_state_codec.h"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace pal4::graphics {
struct FrameRuntimeAccess {
    static void Apply(LibrwDevice& device,const portable::RenderCameraRuntimeState& s)noexcept{device.ApplyCameraRuntimeState(s);}
};
namespace {
using State=portable::RenderFrameRuntimeState;using Root=State::Root;
using actor_state::Require;using actor_state::Capture;
struct SceneView {std::vector<rw::Frame*> frames;std::vector<rw::Atomic*> atomics;};
struct ShadowView {std::vector<rw::Frame*> roots;rw::Frame* light{};};
struct Views {
    std::vector<SceneView> scenes;
    std::vector<std::array<rw::Frame*,2>> actors;
    std::vector<ShadowView> shadows;
    std::map<rw::Frame*,Root> roots;
};
Views Collect(const LibrwDevice& device,std::span<LibrwSceneRenderer* const> scenes,std::span<LibrwActorRenderer* const> actors,std::span<const ShadowFrameOwner> shadows){
    Views v;std::set<rw::Frame*> all;
    auto add=[&](rw::Frame* frame,Root id){Require(frame&&frame->root==frame,"global Frame checkpoint: invalid root");Require(v.roots.emplace(frame,id).second,"global Frame checkpoint: shared root identity");};
    auto count=[&](rw::Frame* frame){Require(frame&&all.insert(frame).second,"global Frame checkpoint: duplicate/shared frame owner");};
    add(device.camera()->getFrame(),{State::Kind::camera,0,0});count(device.camera()->getFrame());
    for(std::size_t i=0;i<scenes.size();++i){
        auto& item=v.scenes.emplace_back();item.frames=scenes[i]->RuntimeFrames();item.atomics=scenes[i]->RuntimeAtomics();
        for(std::size_t j=0;j<item.frames.size();++j){auto* frame=item.frames[j];count(frame);if(!frame->getParent())add(frame,{State::Kind::scene,i,j});}
    }
    for(std::size_t i=0;i<actors.size();++i){
        // Reject unsupported light/camera/native resource owners before saving
        // only their roots. Complete actor state remains with its real owner.
        (void)actors[i]->CaptureRuntimeState();
        const auto roots=actors[i]->RuntimeRoots();v.actors.push_back(roots);
        for(auto* frame:actors[i]->RuntimeFrames())count(frame);
        for(unsigned j=0;j<roots.size();++j)add(roots[j],{State::Kind::actor,i,j});
    }
    for(std::size_t i=0;i<shadows.size();++i){
        const auto& owner=shadows[i];Require(owner.actor&&owner.light,"global Frame checkpoint: missing shadow actor/light");
        auto frames=owner.actor->RuntimeShadowFrames(*owner.light);auto& view=v.shadows.emplace_back();view.light=frames.back();
        for(auto* frame:frames)count(frame);
        for(auto* frame:owner.actor->RuntimeRoots())view.roots.push_back(frame);
        Require(bool(owner.cameras[0])==bool(owner.cameras[1]),"global Frame checkpoint: partial shadow camera pair");
        if(owner.cameras[0])for(auto* frame:owner.cameras){count(frame);view.roots.push_back(frame);}
        for(std::size_t j=0;j<view.roots.size();++j)add(view.roots[j],{State::Kind::shadow,i,j});
    }
    Require(all.size()==static_cast<std::size_t>(rw::Frame::numAllocated),"global Frame checkpoint: omitted live Frame owner, including clean roots");
    for(auto* frame:all)Require(all.contains(frame->root)&&v.roots.contains(frame->root),"global Frame checkpoint: foreign hierarchy root");
    return v;
}
std::vector<rw::Frame*> Dirty(const Views& v){
    std::vector<rw::Frame*> dirty;std::set<rw::Frame*> seen;
    FORLIST(link,rw::engine->frameDirtyList){auto* frame=LLLinkGetData(link,rw::Frame,inDirtyList);
        Require(v.roots.contains(frame)&&seen.insert(frame).second,"global Frame checkpoint: uncoordinated/duplicate dirty root");
        Require(frame->object.privateFlags&rw::Frame::HIERARCHYSYNC,"global Frame checkpoint: linked clean root");dirty.push_back(frame);}
    for(const auto& [frame,id]:v.roots){(void)id;Require(seen.contains(frame)==bool(frame->object.privateFlags&rw::Frame::HIERARCHYSYNC),"global Frame checkpoint: root flags/list differ");}
    return dirty;
}
portable::RenderSceneFrameState CaptureScene(LibrwSceneRenderer& scene,const SceneView& view){
    auto out=scene.RuntimeFrameIdentity();std::map<rw::Frame*,std::size_t> ids;
    for(std::size_t i=0;i<view.frames.size();++i)ids.emplace(view.frames[i],i);
    for(auto* frame:view.frames){auto* parent=frame->getParent();Require(!parent||ids.contains(parent),"global Frame checkpoint: foreign scene parent");
        out.parents.push_back(parent?static_cast<std::int32_t>(ids.at(parent)):-1);out.frames.push_back(Capture(*frame));}
    for(auto* atomic:view.atomics){Require(ids.contains(atomic->getFrame()),"global Frame checkpoint: foreign atomic frame");out.atomic_frames.push_back(ids.at(atomic->getFrame()));
        out.atomics.push_back({atomic->object.object.flags,atomic->object.object.privateFlags,Capture(atomic->boundingSphere),Capture(atomic->worldBoundingSphere)});}
    return out;
}
void ValidateScene(const portable::RenderSceneFrameState& saved,const portable::RenderSceneFrameState& current){
    Require(saved.original_dff==current.original_dff&&saved.world_layout==current.world_layout&&saved.parents==current.parents&&saved.atomic_frames==current.atomic_frames,
        "global Frame restoration: scene source/topology differs");
    Require(saved.frames.size()==current.frames.size()&&saved.atomics.size()==current.atomics.size(),"global Frame restoration: scene count differs");
    for(std::size_t i=0;i<saved.frames.size();++i)actor_state::Validate(saved.frames[i],saved.parents[i]<0);
    for(const auto& atomic:saved.atomics){(void)actor_state::Sphere(atomic.local_sphere);(void)actor_state::Sphere(atomic.world_sphere);}
}
}
State CaptureFrameRuntimeState(const LibrwDevice& device,std::span<LibrwSceneRenderer* const> scenes,std::span<LibrwActorRenderer* const> actors,std::span<const ShadowFrameOwner> shadows){
    State state;state.camera=device.CaptureCameraRuntimeState();const auto v=Collect(device,scenes,actors,shadows);
    for(std::size_t i=0;i<scenes.size();++i)state.scenes.push_back(CaptureScene(*scenes[i],v.scenes[i]));
    for(const auto& pair:v.actors)state.actor_roots.push_back({Capture(*pair[0]),Capture(*pair[1])});
    for(const auto& view:v.shadows){auto& saved=state.shadows.emplace_back();for(auto* frame:view.roots)saved.roots.push_back(Capture(*frame));saved.light=Capture(*view.light);}
    for(auto* frame:Dirty(v))state.dirty_order.push_back(v.roots.at(frame));
    return state;
}
void RestoreFrameRuntimeState(LibrwDevice& device,const State& state,std::span<LibrwSceneRenderer* const> scenes,std::span<LibrwActorRenderer* const> actors,std::span<const ShadowFrameOwner> shadows){
    device.ValidateCameraRuntimeState(state.camera);
    Require(state.version==1&&state.scenes.size()==scenes.size()&&state.actor_roots.size()==actors.size()&&state.shadows.size()==shadows.size(),"global Frame restoration: version/resource count differs");
    const auto v=Collect(device,scenes,actors,shadows);const auto oldDirty=Dirty(v);
    for(std::size_t i=0;i<scenes.size();++i)ValidateScene(state.scenes[i],CaptureScene(*scenes[i],v.scenes[i]));
    for(std::size_t i=0;i<actors.size();++i)for(unsigned j=0;j<2;++j)
        Require(Capture(*v.actors[i][j])==state.actor_roots[i][j],"global Frame restoration: actor roots not restored to saved state/order");
    for(std::size_t i=0;i<v.shadows.size();++i){
        Require(state.shadows[i].roots.size()==v.shadows[i].roots.size(),"global Frame restoration: shadow camera lifecycle differs");
        for(std::size_t j=0;j<v.shadows[i].roots.size();++j)Require(Capture(*v.shadows[i].roots[j])==state.shadows[i].roots[j],"global Frame restoration: shadow roots not restored");
        Require(Capture(*v.shadows[i].light)==state.shadows[i].light,"global Frame restoration: light child not restored");
    }
    std::vector<rw::Frame*> order;std::set<rw::Frame*> seen;
    auto savedRoot=[&](const Root& id)->const portable::ActorFrameState&{
        switch(id.kind){
        case State::Kind::camera:Require(id.resource==0&&id.frame==0,"global Frame restoration: invalid camera identity");return state.camera.frame;
        case State::Kind::scene:Require(id.resource<state.scenes.size()&&id.frame<state.scenes[id.resource].frames.size()&&state.scenes[id.resource].parents[id.frame]<0,"global Frame restoration: invalid scene root");return state.scenes[id.resource].frames[id.frame];
        case State::Kind::actor:Require(id.resource<state.actor_roots.size()&&id.frame<2,"global Frame restoration: invalid actor root");return state.actor_roots[id.resource][id.frame];
        case State::Kind::shadow:Require(id.resource<state.shadows.size()&&id.frame<state.shadows[id.resource].roots.size(),"global Frame restoration: invalid shadow root");return state.shadows[id.resource].roots[id.frame];
        }
        throw std::logic_error("global Frame restoration: unknown root kind");
    };
    std::map<std::tuple<State::Kind,std::size_t,std::size_t>,rw::Frame*> lookup;
    for(const auto& [frame,id]:v.roots)lookup.emplace(std::tuple{id.kind,id.resource,id.frame},frame);
    for(const auto& id:state.dirty_order){const auto& saved=savedRoot(id);const auto found=lookup.find({id.kind,id.resource,id.frame});
        Require(found!=lookup.end()&&seen.insert(found->second).second&&(saved.private_flags&rw::Frame::HIERARCHYSYNC),"global Frame restoration: duplicate/clean/foreign dirty root");order.push_back(found->second);}
    for(const auto& [frame,id]:v.roots)Require(seen.contains(frame)==bool(savedRoot(id).private_flags&rw::Frame::HIERARCHYSYNC),"global Frame restoration: incomplete dirty-root list");
    // The actor owner has already restored its local root order. The global
    // layer may interleave other owners, but cannot contradict that checkpoint.
    std::vector<std::vector<std::size_t>> oldActorOrder(actors.size()),savedActorOrder(actors.size());
    for(auto* frame:oldDirty){const auto& id=v.roots.at(frame);if(id.kind==State::Kind::actor)oldActorOrder[id.resource].push_back(id.frame);}
    for(const auto& id:state.dirty_order)if(id.kind==State::Kind::actor)savedActorOrder[id.resource].push_back(id.frame);
    Require(oldActorOrder==savedActorOrder,"global Frame restoration: actor-local dirty order contradicts restored owner");
    std::vector<std::array<std::vector<std::size_t>,2>> oldShadowOrder(shadows.size()),savedShadowOrder(shadows.size());
    for(auto* frame:oldDirty){const auto& id=v.roots.at(frame);if(id.kind==State::Kind::shadow)oldShadowOrder[id.resource][id.frame/2].push_back(id.frame);}
    for(const auto& id:state.dirty_order)if(id.kind==State::Kind::shadow)savedShadowOrder[id.resource][id.frame/2].push_back(id.frame);
    Require(oldShadowOrder==savedShadowOrder,"global Frame restoration: shadow component dirty order contradicts restored owner");
    // Everything that allocates or validates precedes mutation. Remove actual
    // current links using flags/list validation, never stale LLLink values.
    for(auto* frame:oldDirty)frame->inDirtyList.remove();
    for(std::size_t i=0;i<scenes.size();++i){const auto& saved=state.scenes[i];const auto& view=v.scenes[i];
        for(std::size_t j=0;j<view.frames.size();++j)actor_state::Restore(*view.frames[j],saved.frames[j]);
        for(std::size_t j=0;j<view.atomics.size();++j){auto& atomic=*view.atomics[j];const auto& s=saved.atomics[j];atomic.object.object.flags=s.flags;atomic.object.object.privateFlags=s.private_flags;atomic.boundingSphere=actor_state::Sphere(s.local_sphere);atomic.worldBoundingSphere=actor_state::Sphere(s.world_sphere);}
    }
    FrameRuntimeAccess::Apply(device,state.camera);
    for(auto* frame:order)rw::engine->frameDirtyList.append(&frame->inDirtyList);
}
}
