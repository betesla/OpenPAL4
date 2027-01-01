#include "core/effects/uv_animation.h"
#include "uv_animation_rules.h"
#include "rw_binary.h"
#include <rw.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <set>

namespace pal4::portable {
namespace {
using rw::Need;
// NULL owns its CPU engine. GL3 borrows the device's already-started engine;
// dictionaries must die before that device. Never open a second GL context.
struct Library {
    std::mutex mutex;
    bool owned{};
    Library(){
        if(::rw::Engine::state==::rw::Engine::Started){
            Need(::rw::AnimInterpolatorInfo::find(0x1c0)!=nullptr &&
                 ::rw::AnimInterpolatorInfo::find(0x1c1)!=nullptr,
                 "active librw engine has no UV animation interpolators");
            return;
        }
#ifndef RW_NULL
        throw std::runtime_error("GL3 UV dictionaries require an already-started device");
#else
        Need(::rw::Engine::init(nullptr)!=0,"UV library initialization failed");
        ::rw::registerMatFXPlugin();
        ::rw::registerUVAnimPlugin();
        Need(::rw::Engine::open(nullptr)!=0,"UV library open failed");
        Need(::rw::Engine::start()!=0,"UV library start failed");
        owned=true;
#endif
    }
    ~Library(){if(owned){::rw::Engine::stop();::rw::Engine::close();::rw::Engine::term();}}
};
Library& Runtime(){static Library value;return value;}

// Validate stream bounds and graph invariants before invoking a legacy library
// reader. This is not a second animation evaluator. Initial links are unused by
// the library's first interpolation pairs, as confirmed by the SDK oracle.
void Validate(std::span<const std::uint8_t> bytes){
    rw::Input in(bytes);Need(bytes.size()<=8*1024*1024,"UV dictionary exceeds memory budget");
    const auto root=in.ReadChunk(0,in.Size());Need(root.id==0x2b&&root.end==in.Size(),"invalid UV dictionary");
    const auto parts=in.Children(root);const auto header=rw::First(parts,1);
    Need(header.end-header.begin==4,"invalid UV dictionary header");
    const auto count=in.U32(header.begin);Need(count>0&&count<=64,"invalid UV animation count");
    unsigned actual=0;std::set<std::string> names;
    for(auto part:parts){if(part.id!=0x1b)continue;++actual;
        rw::Range(part.begin,88,part.end);const auto base=part.begin;
        Need(in.U32(base)==0x100,"unsupported UV animation version");
        Need(in.U32(base+4)==0x1c0||in.U32(base+4)==0x1c1,"unsupported UV keyframe scheme");
        const auto frames=in.U32(base+8);Need(frames>=2&&frames<=65536,"invalid UV frame count");
        Need(part.end-base==88+std::size_t(frames)*32,"invalid UV animation size");
        Need(in.U32(base+12)==0,"unsupported UV animation flags");
        const auto duration=in.Float(base+16);Need(duration>0,"invalid UV duration");
        const auto name=in.Text(base+24,base+56);
        Need(!name.empty()&&name.size()<32&&names.insert(name).second,"invalid or duplicate UV animation name");
        unsigned nodes=0;
        for(unsigned i=1;i<frames;++i)if(in.U32(base+88+i*32+28)==0){nodes=i;break;}
        Need(nodes>0&&nodes<=8&&frames>=2*nodes,"UV frame topology has no initial interpolation pairs");
        // Custom data reserves eight map entries. Only getNumNodes() entries
        // are read by the public library evaluator; inactive tail slots in
        // original BJ dictionaries contain non-channel values in that unused tail.
        for(unsigned i=0;i<nodes;++i)Need(in.U32(base+56+i*4)<2,"unsupported active UV channel");
        std::vector<bool> used(frames);double previous_time=0;
        for(unsigned i=0;i<frames;++i){const auto p=base+88+i*32;const auto time=in.Float(p);
            Need(time>=previous_time&&time<=duration,"UV frame times are not ordered");previous_time=time;
            for(unsigned j=0;j<6;++j)(void)in.Float(p+4+j*4);
            if(i<nodes){
                Need(time==0,"UV initial frame time is not zero");
                Need(in.U32(p+28)!=0,"UV initial link prematurely terminates node discovery");
                continue;
            }
            const auto previous=in.U32(p+28);
            Need(previous<i&&!used[previous],"UV frame link is invalid or branched");used[previous]=true;
            Need(time>in.Float(base+88+previous*32),"UV interpolation interval is empty");
            if(i<2*nodes)Need(previous==i-nodes,"UV initial node pairing differs from library contract");
        }
    }
    Need(actual==count,"UV animation count mismatch");
}
}
struct UvAnimationDictionary::Impl {
    ::rw::UVAnimDictionary* dictionary{};
    std::vector<std::string> clips;
    std::shared_ptr<const std::vector<std::uint8_t>> source;
    explicit Impl(std::span<const std::uint8_t> bytes,std::shared_ptr<const std::vector<std::uint8_t>> owner={}){
        Validate(bytes);
        // Preserve the existing validation hook. Clip identities follow stream
        // order, not the dictionary's implementation-specific traversal order.
        rw::Input input(bytes);
        for(const auto part:input.Children(input.ReadChunk(0,input.Size())))if(part.id==0x1b){
            rw::Range(part.begin,56,part.end);
            clips.push_back(input.Text(part.begin+24,part.begin+56));
        }
        auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);
        source=owner?std::move(owner):std::make_shared<const std::vector<std::uint8_t>>(bytes.begin(),bytes.end());
        Need(::rw::Engine::state==::rw::Engine::Started,"UV dictionary requires a live librw engine");
        ::rw::StreamMemory stream;stream.open(const_cast<std::uint8_t*>(bytes.data()),static_cast<::rw::uint32>(bytes.size()));
        Need(::rw::findChunk(&stream,::rw::ID_UVANIMDICT,nullptr,nullptr),"UV dictionary chunk missing");
        dictionary=::rw::UVAnimDictionary::streamRead(&stream);stream.close();
        Need(dictionary!=nullptr,"UV library could not decode dictionary");
    }
    ~Impl(){auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);if(dictionary)dictionary->destroy();}
};
UvAnimationDictionary::UvAnimationDictionary(std::span<const std::uint8_t> bytes):impl_(std::make_unique<Impl>(bytes)){}
UvAnimationDictionary::UvAnimationDictionary(std::shared_ptr<const std::vector<std::uint8_t>> bytes){Need(bool(bytes),"UV source owner absent");impl_=std::make_shared<Impl>(*bytes,bytes);}
UvAnimationDictionary::~UvAnimationDictionary()=default;
void UvAnimationDictionary::WithCurrent(std::span<const UvAnimationSlots> bindings,const std::function<void()>& read)const{
    auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);Need(::rw::Engine::state==::rw::Engine::Started&&bool(read),"UV stream scope requires a live library and reader");
    for(const auto& material:bindings)for(const auto& name:material)if(!name.empty())Need(impl_->dictionary->find(name.c_str())!=nullptr,"streamed material UV animation is missing");
    struct Restore {::rw::UVAnimDictionary* previous;~Restore(){::rw::currentUVAnimDictionary=previous;}} restore{::rw::currentUVAnimDictionary};
    ::rw::currentUVAnimDictionary=impl_->dictionary;read();
}
std::vector<DrawAppearance> UvAnimationDictionary::Evaluate(const Scene& scene,float seconds) const {
    Need(std::isfinite(seconds)&&seconds>=0,"invalid UV animation time");
    auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);
    Need(::rw::Engine::state==::rw::Engine::Started,"UV evaluation outlived its librw device");
    std::vector<DrawAppearance> output;output.reserve(scene.draws.size());
    std::map<std::string,std::array<UvTransform,2>> evaluated;
    for(const auto& draw:scene.draws){
        DrawAppearance result;result.visible=true;std::copy_n(draw.color,4,result.color.begin());
        for(const auto& name:draw.uv_animations){if(name.empty())continue;
            auto found=evaluated.find(name);
            if(found==evaluated.end()){
                auto* anim=impl_->dictionary->find(name.c_str());Need(anim!=nullptr,"bound material UV animation is missing");
                auto* interp=::rw::AnimInterpolator::create(anim->getNumNodes(),anim->interpInfo->interpKeyFrameSize);
                Need(interp!=nullptr,"UV interpolator allocation failed");
                std::array<::rw::Matrix,2> transforms;for(auto& matrix:transforms)matrix.setIdentity();
                interp->setCurrentAnim(anim);
                // Upstream addTime discards the remainder when wrapping. Pass
                // an absolute reduced time and let its registered callbacks
                // perform all interpolation and matrix construction.
                float time=seconds;if(time>anim->duration){time=std::fmod(time,anim->duration);if(time==0)time=anim->duration;}
                interp->addTime(time);
                auto* custom=::rw::UVAnimCustomData::get(anim);
                for(int i=0;i<interp->numNodes;++i){::rw::Matrix matrix;matrix.setIdentity();interp->applyCB(&matrix,interp->getInterpFrame(i));transforms[custom->nodeToUVChannel[i]].transform(&matrix,::rw::COMBINEPRECONCAT);}
                interp->destroy();
                std::array<UvTransform,2> value;
                for(unsigned i=0;i<2;++i){const auto& m=transforms[i];value[i]={m.right.x,m.right.y,m.up.x,m.up.y,m.pos.x,m.pos.y};}
                found=evaluated.emplace(name,value).first;
            }
            // Slot composition uses the same library matrix operations as
            // UVAnim::applyUpdate; do not replace it with private SDK math.
            for(unsigned channel=0;channel<2;++channel){
                const auto& a=result.uv[channel];const auto& b=found->second[channel];
                ::rw::Matrix left,right;left.setIdentity();right.setIdentity();
                auto assign=[](::rw::Matrix& m,const UvTransform& v){m.right.x=v[0];m.right.y=v[1];m.up.x=v[2];m.up.y=v[3];m.pos.x=v[4];m.pos.y=v[5];m.update();};
                assign(left,a);assign(right,b);left.transform(&right,::rw::COMBINEPRECONCAT);
                result.uv[channel]={left.right.x,left.right.y,left.up.x,left.up.y,left.pos.x,left.pos.y};
            }
        }
        output.push_back(result);
    }
    return output;
}

namespace {
UvTransform NumericUv(const ::rw::Matrix& m){return {m.right.x,m.right.y,m.up.x,m.up.y,m.pos.x,m.pos.y};}
void AssignUv(::rw::Matrix& m,const UvTransform& value){
    m.setIdentity();m.right.x=value[0];m.right.y=value[1];m.up.x=value[2];m.up.y=value[3];m.pos.x=value[4];m.pos.y=value[5];m.update();
}
struct MaterialDelete {void operator()(::rw::Material* p)const{if(p)p->destroy();}};
}
struct UvAnimationPlayback::Impl {
    std::shared_ptr<UvAnimationDictionary::Impl> dictionary;
    std::vector<UvAnimationSlots> slots;
    uv_rules::Plan plan;
    std::vector<std::unique_ptr<::rw::Material,MaterialDelete>> materials;
    Impl(std::shared_ptr<UvAnimationDictionary::Impl> owner,std::span<const UvAnimationSlots> bindings)
        :Impl(std::move(owner),bindings,nullptr){}
    Impl(std::shared_ptr<UvAnimationDictionary::Impl> owner,std::span<const UvAnimationSlots> bindings,
         const uv_rules::Plan* restoring):dictionary(std::move(owner)){
        Need(bindings.size()<=65536,"UV material count exceeds budget");
        slots.assign(bindings.begin(),bindings.end());
        // Resolve all source references before making a decision. Guest code
        // never runs while holding the graphics library's global mutex.
        if(restoring)plan=*restoring;
        else if(mods::rules::bound(uv_rules::api)){
            std::map<std::string,std::size_t> resolved;
            {
                auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);Live();
                for(const auto& material:slots)for(const auto& name:material)if(!name.empty() && !resolved.contains(name)){
                    // The SDK lookup is case-insensitive. Keep the material's
                    // exact spelling for checkpoint identity on an unchanged choice.
                    auto* anim=dictionary->dictionary->find(name.c_str());
                    Need(anim!=nullptr,"bound material UV animation is missing");
                    const auto& clips=dictionary->clips;
                    auto found=std::find(clips.begin(),clips.end(),::rw::UVAnimCustomData::get(anim)->name);
                    Need(found!=clips.end(),"missing UV dictionary clip");
                    resolved.emplace(name,static_cast<std::size_t>(found-clips.begin()));
                }
            }
            plan=uv_rules::Plan::Bind(slots,dictionary->clips,resolved,*dictionary->source);
        }
        auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);Live();
        for(const auto& material:slots)for(const auto& name:material)if(!name.empty())
            Need(dictionary->dictionary->find(name.c_str())!=nullptr,"bound material UV animation is missing");
        materials.resize(slots.size());
        try{
            for(std::size_t index=0;index<slots.size();++index){
                if(std::none_of(slots[index].begin(),slots[index].end(),[](const auto& name){return !name.empty();}))continue;
                auto& material=materials[index];material.reset(::rw::Material::create());Need(bool(material),"UV material allocation failed");
                ::rw::MatFX::setEffects(material.get(),::rw::MatFX::UVTRANSFORM);
                for(unsigned slot=0;slot<8;++slot)if(!slots[index][slot].empty())
                    Need(::rw::UVAnim::setAnimation(material.get(),dictionary->dictionary->find(slots[index][slot].c_str()),slot)!=0,"UV material binding failed");
                if(!restoring && !plan.playback.empty() && plan.playback[index].phase>0){
                    const float phase=plan.playback[index].phase;
                    auto* uv=::rw::UVAnim::get(material.get());
                    for(auto* interp:uv->interp)if(interp)interp->addTime(phase*interp->currentAnim->duration);
                    ::rw::UVAnim::applyUpdate(material.get());
                }
            }
        }catch(...){materials.clear();throw;}
    }
    ~Impl(){auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);materials.clear();}
    void Live()const{Need(::rw::Engine::state==::rw::Engine::Started,"UV playback outlived its librw engine");}
    std::array<UvTransform,2> Read(std::size_t index)const{
        std::array<UvTransform,2> result{kIdentityUv,kIdentityUv};const auto& material=materials.at(index);
        if(material){const auto* uv=::rw::UVAnim::get(material.get());for(unsigned channel=0;channel<2;++channel)if(uv->uv[channel])result[channel]=NumericUv(*uv->uv[channel]);}
        return result;
    }
};
UvAnimationPlayback::UvAnimationPlayback(std::unique_ptr<Impl> impl):impl_(std::move(impl)){}
UvAnimationPlayback::~UvAnimationPlayback()=default;
std::unique_ptr<UvAnimationPlayback> UvAnimationDictionary::Bind(std::span<const UvAnimationSlots> materials)const{
    return std::unique_ptr<UvAnimationPlayback>(new UvAnimationPlayback(std::make_unique<UvAnimationPlayback::Impl>(impl_,materials)));
}
void UvAnimationPlayback::Advance(std::size_t index,float elapsed){
    ValidateAdvance(index,elapsed);
    auto& runtime=Runtime();
    float time=0,duration=0;
    if(!impl_->plan.playback.empty() && impl_->plan.playback[index].dynamic){
        std::lock_guard lock(runtime.mutex);
        const auto* uv=::rw::UVAnim::get(impl_->materials[index].get());
        for(const auto* interp:uv->interp)if(interp){
            time=interp->currentTime;duration=interp->currentAnim->duration;break;
        }
    }
    float step=impl_->plan.Step(index,elapsed,time,duration);
    std::lock_guard lock(runtime.mutex);impl_->Live();
    const auto& material=impl_->materials.at(index);
    if(!material)return;
    if(step!=elapsed){
        // The engine's preflight covered the source step only. A policy
        // cannot turn a valid world tick into a partially advanced frame.
        const auto* uv=::rw::UVAnim::get(material.get());
        for(const auto* interp:uv->interp)if(interp &&
            (!std::isfinite(interp->currentTime+step) || double(step)/interp->currentAnim->duration>65536)){
            step=elapsed;break;
        }
    }
    ::rw::UVAnim::addTime(material.get(),step);
}
void UvAnimationPlayback::ValidateAdvance(std::size_t index,float elapsed)const{
    Need(std::isfinite(elapsed)&&elapsed>=0,"invalid UV material elapsed time");auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);impl_->Live();
    const auto& material=impl_->materials.at(index);if(!material)return;
    const auto* uv=::rw::UVAnim::get(material.get());
    // Check the whole operation before changing any slot. This bound prevents
    // non-progressing float subtraction and unreasonable single-call work;
    // it does not clamp or replace an unsupported time input.
    for(const auto* interp:uv->interp)if(interp)
        Need(std::isfinite(interp->currentTime+elapsed)&&double(elapsed)/interp->currentAnim->duration<=65536,"UV material step exceeds cycle budget");
}
void UvAnimationPlayback::Apply(std::size_t index){
    auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);impl_->Live();const auto& material=impl_->materials.at(index);
    if(material)::rw::UVAnim::applyUpdate(material.get());
}
std::array<UvTransform,2> UvAnimationPlayback::Matrices(std::size_t index)const{
    auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);impl_->Live();return impl_->Read(index);
}
UvAnimationPlaybackState UvAnimationPlayback::Capture()const{
    auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);impl_->Live();UvAnimationPlaybackState result;result.source=impl_->dictionary->source;
    for(std::size_t index=0;index<impl_->slots.size();++index){UvMaterialAnimationState state;state.slots=impl_->slots[index];state.matrices=impl_->Read(index);
        if(const auto& material=impl_->materials[index]){const auto* uv=::rw::UVAnim::get(material.get());for(unsigned slot=0;slot<8;++slot)if(uv->interp[slot])state.times[slot]=uv->interp[slot]->currentTime;}
        result.materials.push_back(std::move(state));
    }
    return result;
}
void UvAnimationPlayback::Restore(const UvAnimationPlaybackState& state){
    Need(state.source&&*state.source==*impl_->dictionary->source&&state.materials.size()==impl_->slots.size(),"UV playback checkpoint source differs");
    auto next=std::make_unique<Impl>(impl_->dictionary,impl_->slots,&impl_->plan);
    {
        auto& runtime=Runtime();std::lock_guard lock(runtime.mutex);next->Live();
        for(std::size_t index=0;index<next->slots.size();++index){const auto& saved=state.materials[index];Need(saved.slots==next->slots[index],"UV checkpoint material binding differs");
            for(const auto& channel:saved.matrices)for(float value:channel)Need(std::isfinite(value),"non-finite UV checkpoint matrix");
            auto* uv=next->materials[index]?::rw::UVAnim::get(next->materials[index].get()):nullptr;
            for(unsigned slot=0;slot<8;++slot){const float time=saved.times[slot];Need(std::isfinite(time)&&time>=0,"invalid UV checkpoint time");
                if(uv&&uv->interp[slot]){Need(time<=uv->interp[slot]->currentAnim->duration,"UV checkpoint time exceeds duration");uv->interp[slot]->addTime(time);}
                else Need(time==0,"UV checkpoint has an unbound clock");
            }
            if(uv)for(unsigned channel=0;channel<2;++channel)AssignUv(*uv->uv[channel],saved.matrices[channel]);
            else Need(saved.matrices==std::array<UvTransform,2>{kIdentityUv,kIdentityUv},"UV checkpoint has an unbound matrix");
        }
    }
    impl_.swap(next);
}
}
