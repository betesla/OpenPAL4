#include "atomic_frustum.h"
#include "core/compat/rw_plugin_8452_render.h"
#include "core/compat/rw_math_compat.h"
#include <rw.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>

namespace pal4::graphics {
namespace {
using Word=std::uint32_t;
constexpr Word first_atomic=0x10000,stride=256,first_frame=0x400000,clump=1,camera_role=1;
constexpr Word lower_callback=1,frustum_callback=2;
constexpr RwPlugin8452State layout{1,96};
void Require(bool ok,const char* text){if(!ok)throw std::logic_error(text);}
}
struct AtomicFrustumCallbacks::Impl final:IRwPlugin8452Runtime {
    std::span<rw::Atomic* const> atomics;
    std::vector<portable::ActorFrustumCallbackState> states;
    std::optional<std::size_t> dispatching;
    const std::function<portable::Matrix()>* matrix_reader{};
    const std::function<void()>* continuation{};
    portable::Matrix matrix{};
    rw::Camera* camera{};
    std::size_t wrappers{};
    explicit Impl(std::span<rw::Atomic* const> source):atomics(source),states(source.size()){
        Require(source.size()<(first_frame-first_atomic)/stride,"8452 native Atomic view exceeds bounded roles");
        for(std::size_t i=0;i<source.size();++i){Require(source[i]!=nullptr,"8452 native Atomic absent");(void)RwPlugin8452::GeometryConstruct(Atomic(i),layout,*this);}
    }
    void RequireBaseTarget(std::size_t index)const{
        const auto* geometry=atomics[index]->geometry;
        if(!geometry||geometry->numMorphTargets<1)throw std::logic_error("8452 Atomic "+std::to_string(index)+" has no base morph target");
    }
    Word Atomic(std::size_t i)const{return first_atomic+static_cast<Word>(i)*stride;}
    std::pair<std::size_t,Word> Field(Word address)const{
        Require(address>=first_atomic,"8452 foreign Atomic role");const auto offset=address-first_atomic;const auto index=offset/stride;
        Require(index<atomics.size(),"8452 Atomic role exceeds resource");return {index,offset%stride};
    }
    Word ReadWord(Word address)override{
        const auto [i,field]=Field(address);
        return ReadField(i,field);
    }
    Word ReadField(std::size_t i,Word field)const{
        const auto& state=states[i];const auto& sphere=atomics[i]->boundingSphere;
        switch(field){
        case 4:return first_frame+static_cast<Word>(i)*64;
        case 28:return std::bit_cast<Word>(sphere.center.x);case 32:return std::bit_cast<Word>(sphere.center.y);
        case 36:return std::bit_cast<Word>(sphere.center.z);case 40:return std::bit_cast<Word>(sphere.radius);
        case 72:return state.current_callback;
        // The actual native producer renders target0 and has no Atomic morph
        // interpolation API. Stored extra targets do not imply active morphing:
        // original Q01 resources retain31/47/71 targets with start=end=0,
        // position=0 and the sphere-resync bit clear. HAnim is independent.
        case 76:return 0;
        case 96:return state.saved_callback;case 100:return state.classification;case 104:return state.active;
        default:throw std::logic_error("8452 native field is not bound");
        }
    }
    void WriteWord(Word address,Word value)override{
        const auto [i,field]=Field(address);
        WriteField(i,field,value);
    }
    void WriteField(std::size_t i,Word field,Word value){
        auto& state=states[i];
        switch(field){
        case 72:if(state.current_callback==frustum_callback)--wrappers;if(value==frustum_callback)++wrappers;state.current_callback=value;break;
        case 96:state.saved_callback=value;break;
        case 100:state.classification=value;break;case 104:state.active=value;break;
        default:throw std::logic_error("8452 native write is not bound");
        }
    }
    // Dispatch already checked the index. Constant field offsets let the
    // compiler drop the synthetic address decoding on this hot path.
    struct BoundWords {
        Impl& runtime;
        std::size_t index;
        Word Read(Word offset)const{return runtime.ReadField(index,offset);}
        void Write(Word offset,Word value)const{runtime.WriteField(index,offset,value);}
    };
    std::int32_t RegisterEngine(Word,Word,RwPlugin8452Callback,RwPlugin8452Callback)override{throw std::logic_error("8452 layout is backend-owned");}
    std::int32_t RegisterGeometry(Word,Word,RwPlugin8452Callback,RwPlugin8452Callback,RwPlugin8452Callback)override{throw std::logic_error("8452 layout is backend-owned");}
    std::int32_t RegisterGeometryStream(Word,RwPlugin8452Callback,RwPlugin8452Callback,RwPlugin8452Callback)override{throw std::logic_error("8452 layout is backend-owned");}
    Word ForAllAtomics(Word owner,RwPlugin8452Callback callback)override{
        Require(owner==clump,"8452 foreign Clump role");
        for(std::size_t i=0;i<atomics.size();++i){
            if(callback==RwPlugin8452Callback::ProcessAtomic)(void)RwPlugin8452::ProcessAtomic(Atomic(i),layout,*this);
            else if(callback==RwPlugin8452Callback::ResetAtomic)(void)RwPlugin8452::ResetAtomic(Atomic(i),layout,*this);
            else throw std::logic_error("8452 foreign traversal");
        }
        return owner;
    }
    void ForAllAtomicsQuery(Word owner,RwPlugin8452Callback callback,Word& result)override{
        Require(owner==clump&&callback==RwPlugin8452Callback::QueryAtomic,"8452 foreign query");
        for(std::size_t i=0;i<atomics.size();++i)if(!RwPlugin8452::QueryAtomic(Atomic(i),result,layout,*this))break;
    }
    Word CustomRenderCallback()override{return frustum_callback;}
    Word DefaultRenderCallback()override{return lower_callback;}
    Word ActiveCamera()override{camera=static_cast<rw::Camera*>(rw::engine->currentCamera);return camera?camera_role:0;}
    Word GetObjectTransform(Word frame)override{
        Require(dispatching&&matrix_reader&&frame==first_frame+*dispatching*64,"8452 foreign source Frame");
        const auto next=(*matrix_reader)();
        // The reader is live even on a shared Frame. Only reuse validation
        // of the exact numeric bits (matrix starts zero-initialized).
        if(std::memcmp(next.data(),matrix.data(),sizeof(float)*next.size())!=0){
            for(float value:next)Require(std::isfinite(value),"8452 source matrix is nonfinite");
            matrix=next;
        }
        return frame;
    }
    void ResyncAtomicSphere(Word)override{throw std::logic_error("8452 morph interpolation is not bound");}
    void CalculateSphere(RwPlugin8452Sphere& sphere,Word frame)override{
        Require(dispatching&&frame==first_frame+*dispatching*64,"8452 foreign sphere transform");
        const auto point=portable::rw_math::TransformPoint(matrix,{sphere.x,sphere.y,sphere.z});
        sphere.x=point[0];sphere.y=point[1];sphere.z=point[2];
    }
    std::int32_t FrustumTestSphere(Word role,const RwPlugin8452Sphere& sphere)override{
        Require(role==camera_role&&camera,"8452 current camera absent");const rw::Sphere native{{sphere.x,sphere.y,sphere.z},sphere.radius};
        return camera->frustumTestSphere(&native);
    }
    void InvokeRender(Word callback,Word object)override{
        Require(dispatching&&continuation&&callback==lower_callback&&object==Atomic(*dispatching),"8452 saved render chain is unbound");(*continuation)();
    }
};
AtomicFrustumCallbacks::AtomicFrustumCallbacks(std::span<rw::Atomic* const> atomics):impl_(std::make_unique<Impl>(atomics)){}
AtomicFrustumCallbacks::~AtomicFrustumCallbacks()=default;
void AtomicFrustumCallbacks::SetEnabled(bool enabled){
    auto& r=*impl_;Require(!r.dispatching,"8452 binding during render callback");
    if(enabled){for(std::size_t i=0;i<r.atomics.size();++i)r.RequireBaseTarget(i);
        (void)RwPlugin8452::ProcessClump(clump,r);}
    else (void)RwPlugin8452::ResetClump(clump,r);
}
bool AtomicFrustumCallbacks::HasWrapper()const{return impl_->wrappers!=0;}
bool AtomicFrustumCallbacks::CollisionAllowed()const{return RwPlugin8452::QueryClump(clump,*impl_)!=0;}
void AtomicFrustumCallbacks::Dispatch(std::size_t index,const std::function<portable::Matrix()>& reader,const std::function<void()>& continuation){
    auto& r=*impl_;Require(!r.dispatching&&index<r.atomics.size()&&reader&&continuation,"8452 invalid/reentrant render dispatch");
    r.dispatching=index;r.matrix_reader=&reader;r.continuation=&continuation;
    struct Guard {Impl& r;~Guard(){r.dispatching.reset();r.matrix_reader=nullptr;r.continuation=nullptr;r.camera=nullptr;}} guard{r};
    const auto callback=r.states[index].current_callback;
    if(callback==frustum_callback)
        (void)pal4::detail::RenderAtomic8452(r.Atomic(index),layout,r,Impl::BoundWords{r,index});
    else r.InvokeRender(callback,r.Atomic(index));
}
std::vector<portable::ActorFrustumCallbackState> AtomicFrustumCallbacks::Capture()const{
    Require(!impl_->dispatching,"8452 checkpoint during render callback");return impl_->states;
}
void AtomicFrustumCallbacks::Validate(std::span<const portable::ActorFrustumCallbackState> states)const{
    Require(states.size()==impl_->states.size(),"8452 checkpoint Atomic count differs");
    for(const auto& state:states){
        Require((state.current_callback==lower_callback||state.current_callback==frustum_callback)&&state.saved_callback<=lower_callback&&state.classification<=2,"8452 checkpoint callback/classification invalid");
        Require(state.current_callback!=frustum_callback||state.saved_callback==lower_callback,"8452 checkpoint saved chain is unbound");
    }
    for(std::size_t i=0;i<states.size();++i)if(states[i].saved_callback||states[i].active||states[i].current_callback==frustum_callback)
        impl_->RequireBaseTarget(i);
}
void AtomicFrustumCallbacks::Restore(std::span<const portable::ActorFrustumCallbackState> states){
    Require(!impl_->dispatching,"8452 restore during render callback");Validate(states);impl_->states.assign(states.begin(),states.end());
    impl_->wrappers=std::count_if(states.begin(),states.end(),[](const auto& state){return state.current_callback==frustum_callback;});
}
}
