#include "core/effects/atomic_distance.h"
#include "core/session/quality_policy.h"
#include "core/scene/clump_distance_source.h"
#include "core/compat/rw_math_compat.h"
#include "core/compat/rw_plugin_8450.h"
#include "core/compat/rw_plugin_8450_render.h"
#include "core/scripting/script_builtin_forwarders.h"
#include "core/scripting/global_data_settings.h"
#include "core/math/native_game_vector_math.h"
#include "core/scene/game_world_material_operations.h"
#include <bit>
#include <cmath>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <ostream>
#include <stdexcept>

namespace pal4::portable {
namespace {
#ifndef PAL4_DISTANCE_HASH_MEMORY
#define PAL4_DISTANCE_HASH_MEMORY 0
#endif
#ifndef PAL4_DISTANCE_TRACE
#define PAL4_DISTANCE_TRACE 0
#endif
void Require(bool valid,const char* message){if(!valid)throw std::logic_error(message);}
constexpr pal4::RwPlugin8450State layout{16,96};
constexpr unsigned engine_base=0x1000,camera_base=0x2000,camera_matrix=0x4000,clump=0x8000;
constexpr unsigned atomic_base=0x10000,frame_base=0x200000,geometry_base=0x400000,material_base=0x600000,list_base=0x800000;
// The synthetic address space is sparse. Three bounded direct lookups avoid
// tree/hash probes without allocating an address-sized array per actor.
// Existing bindings are word-aligned; non-aligned addresses remain unbound.
#if !PAL4_DISTANCE_HASH_MEMORY
class PagedWords {
    static_assert(sizeof(unsigned)==4);
    struct Page {std::array<unsigned,256> words{};std::array<std::uint64_t,4> valid{};};
    struct Leaf {std::array<std::unique_ptr<Page>,256> pages;};
    struct Directory {std::array<std::unique_ptr<Leaf>,256> leaves;};
    std::array<std::unique_ptr<Directory>,64> directories_{};
    Page* FindPage(unsigned address)const noexcept {
        const auto& directory=directories_[address>>26];if(!directory)return nullptr;
        const auto& leaf=directory->leaves[(address>>18)&255u];if(!leaf)return nullptr;
        return leaf->pages[(address>>10)&255u].get();
    }
public:
    // Each 128-byte record fits wholly inside a single, individually owned
    // 1 KiB page. Bind only after all fields have been installed, retaining
    // live words so that a callback can reset or re-register the clump.
    struct AtomicWords {
        unsigned* base;
        unsigned Read(unsigned offset)const{return base[offset/4];}
        // Most out-of-range callbacks repeatedly clear an already zero flag.
        // This view is private RAM; traced writes use Atomic8450Words instead.
        void Write(unsigned offset,unsigned value)const{
            if(base[offset/4]!=value)base[offset/4]=value;
        }
    };
    AtomicWords BindAtomic(unsigned address)const{
        static_assert(layout.atomic_offset==96);
        auto* page=FindPage(address);
        Require(page && address%128==0,"invalid distance Atomic page");
        return {page->words.data()+((address>>2)&255u)};
    }
    unsigned* Find(unsigned address)const noexcept {
        if(address&3u)return nullptr;
        auto* page=FindPage(address);if(!page)return nullptr;
        const auto slot=(address>>2)&255u;
        if(!(page->valid[slot>>6]&(std::uint64_t{1}<<(slot&63u))))return nullptr;
        return &page->words[slot];
    }
    unsigned& Bind(unsigned address,unsigned value){
        Require((address&3u)==0,"unaligned distance plugin binding");
        auto& directory=directories_[address>>26];if(!directory)directory=std::make_unique<Directory>();
        auto& leaf=directory->leaves[(address>>18)&255u];if(!leaf)leaf=std::make_unique<Leaf>();
        auto& page=leaf->pages[(address>>10)&255u];if(!page)page=std::make_unique<Page>();
        const auto slot=(address>>2)&255u;page->words[slot]=value;
        page->valid[slot>>6]|=std::uint64_t{1}<<(slot&63u);
        return page->words[slot];
    }
};
#endif
struct EngineWords {std::array<unsigned,2> words{};unsigned changes{},scale{},multiplier{1};};
unsigned Atomic(unsigned i){return atomic_base+128*i;}
unsigned Geometry(unsigned i){return geometry_base+64*i;}
unsigned Material(unsigned i){return material_base+8*i;}
unsigned Frame(unsigned i){return frame_base+64*i;}
Matrix Multiply(const Matrix& a,const Matrix& b){Matrix m{};for(unsigned c=0;c<4;++c)for(unsigned r=0;r<4;++r)for(unsigned k=0;k<4;++k)m[c*4+r]+=a[k*4+r]*b[c*4+k];return m;}
class Runtime final:public pal4::IRwPlugin8450Runtime,public pal4::IScriptCameraDistanceRuntime,public pal4::IGameWorldMaterialFlagRuntime {
public:
    EngineWords& engine;
    const ActorRenderBindings* bindings{};
    std::span<const ActorAtomicSphere> spheres;
    std::size_t frame_count{};
    struct AtomicSlot {
#if PAL4_DISTANCE_TRACE || PAL4_DISTANCE_HASH_MEMORY
        pal4::detail::Atomic8450Words words;
#else
        PagedWords::AtomicWords words;
#endif
        std::size_t first{},count{};
    };
    std::vector<AtomicSlot> slots;
    std::vector<std::size_t> draw_indices;
#if PAL4_DISTANCE_HASH_MEMORY
    std::unordered_map<unsigned,unsigned> memory;
#else
    PagedWords memory;
#if !PAL4_DISTANCE_TRACE
    // Pages never move or unbind. Index the actual words by geometry and
    // material identity, not by Atomic: a shared material can be modified
    // by another callback (even a non-drawing one) before this read.
    std::vector<const unsigned*> geometry_flags,material_colors;
#endif
#endif
    std::vector<Matrix> transforms;
    std::array<float,3> camera{};
    std::vector<DrawAppearance> draws;
    // Only static clumps opt in. Draws of a distant clump are usually sparse;
    // don't write the entire appearance array just to undo last frame's work.
    bool world_clump{},world_snapshot{};
    std::vector<std::size_t> shown;
    unsigned frames{},callbacks{},culled{},faded{};
#if PAL4_DISTANCE_TRACE
    struct Event {char kind;unsigned address,value;};
    std::vector<Event> events;
    unsigned TraceRead(unsigned address,unsigned value){events.push_back({'r',address,value});return value;}
    void TraceWrite(unsigned address,unsigned value){events.push_back({'w',address,value});}
#else
    unsigned TraceRead(unsigned,unsigned value){return value;}
    void TraceWrite(unsigned,unsigned){}
#endif
    struct CenterSample {std::array<unsigned,3> bits{};unsigned frame{};bool reusable{},render_only{};};
    double last_distance{};
    std::vector<CenterSample> center_samples;
    bool has_geometry_flags{};
    bool direct_atomics{};
    const ActorAtomicContext* active_atomic{};
    explicit Runtime(EngineWords& state):engine(state){}
    unsigned* FindWord(unsigned address){
#if PAL4_DISTANCE_HASH_MEMORY
        const auto it=memory.find(address);return it==memory.end()?nullptr:&it->second;
#else
        return memory.Find(address);
#endif
    }
    unsigned& BindWord(unsigned address,unsigned value){
#if PAL4_DISTANCE_HASH_MEMORY
        auto& word=memory[address];word=value;return word;
#else
        return memory.Bind(address,value);
#endif
    }
    std::int32_t RegisterEngine(unsigned,unsigned,pal4::RwPlugin8450Callback,pal4::RwPlugin8450Callback) override{throw std::logic_error("static portable plugin layout");}
    unsigned EngineBase() override{return engine_base;}
    // Registration is a native RW lifecycle operation, not an emulated engine.
    std::int32_t RegisterAtomic(unsigned,unsigned,pal4::RwPlugin8450Callback,pal4::RwPlugin8450Callback,pal4::RwPlugin8450Callback) override{throw std::logic_error("static portable plugin layout");}
    std::int32_t RegisterAtomicStream(unsigned,pal4::RwPlugin8450Callback,pal4::RwPlugin8450Callback,pal4::RwPlugin8450Callback) override{throw std::logic_error("static portable plugin layout");}
    unsigned ReadWord(unsigned address) override {
        if(address==engine_base+16 || address==engine_base+20)return TraceRead(address,engine.words[(address-engine_base-16)/4]);
        if(address==engine_base)return TraceRead(address,camera_base);
        if(address==camera_base+4)return TraceRead(address,camera_matrix);
        if(address>=camera_matrix+48 && address<camera_matrix+60 && address%4==0)return TraceRead(address,std::bit_cast<unsigned>(camera[(address-camera_matrix-48)/4]));
        const auto* found=FindWord(address);Require(found!=nullptr,"unbound distance plugin read");return TraceRead(address,*found);
    }
    void WriteWord(unsigned address,unsigned value) override {
        if(address==engine_base+16 || address==engine_base+20){TraceWrite(address,value);engine.words[(address-engine_base-16)/4]=value;return;}
        auto* found=FindWord(address);Require(found!=nullptr,"unbound distance plugin write");TraceWrite(address,value);*found=value;
    }
    unsigned GeometryOfAtomic(unsigned atomic) override{return ReadWord(atomic+24);}
    unsigned GeometryFlags(unsigned geometry) override{return ReadWord(geometry+8);}
    void SetGeometryFlags(unsigned geometry,unsigned flags) override{WriteWord(geometry+8,flags);}
    std::int32_t MaterialCount(unsigned geometry) override{return static_cast<std::int32_t>(ReadWord(geometry+36));}
    unsigned MaterialAt(unsigned geometry,std::int32_t index) override{return ReadWord(ReadWord(geometry+32)+4*static_cast<unsigned>(index));}
    void SetMaterialFlags(unsigned material,unsigned rgba) override{WriteWord(material+4,rgba);}
    unsigned ForAllClumpAtomics(unsigned object,unsigned rgba) override{
        Require(object==clump && bindings,"invalid material clump");
        for(unsigned i=0;i<bindings->atomics.size();++i)
            (void)pal4::GameWorldMaterialOperations::SetAtomicFlags(Atomic(i),rgba,*this);
        return object;
    }
    unsigned SetDistanceOptimization(unsigned value) override{return pal4::RwPlugin8450::SetEngineInt(value,layout,*this);}
    unsigned RenderCallbackAddress() override{return 2;}
    unsigned DefaultRenderCallbackAddress() override{return 1;}
    unsigned ForAllAtomics(unsigned object,pal4::RwPlugin8450Callback callback,unsigned) override {
        Require(object==clump && bindings,"invalid distance clump");
        for(unsigned i=0;i<spheres.size();++i) {
            if(callback==pal4::RwPlugin8450Callback::ProcessAtomic)(void)pal4::RwPlugin8450::ProcessAtomic(Atomic(i),layout,*this);
            else if(callback==pal4::RwPlugin8450Callback::ResetAtomic)(void)pal4::RwPlugin8450::ResetAtomic(Atomic(i),layout,*this);
            else throw std::logic_error("unbound distance traversal");
        }
        return object;
    }
    void ForAllAtomicsWithOutput(unsigned,pal4::RwPlugin8450Callback,unsigned&) override{throw std::logic_error("unbound distance query");}
    void ResyncAtomic(unsigned) override{throw std::logic_error("unbound morph interpolation");}
    unsigned ObjectTransform(unsigned object) override{
        if(active_atomic){
            if(object==camera_matrix){
                const auto next=active_atomic->camera_position();
                for(auto value:next)Require(std::isfinite(value),"invalid native distance camera");
                camera=next;
            }else{
                Require(object==Frame(static_cast<unsigned>(spheres[active_atomic->atomic].frame)),"foreign native distance Frame");
                const auto next=active_atomic->world_matrix();
                // Shared source Frames are common. Still call every getter:
                // even two consecutive Atomics can observe different LTMs.
                // resize value-initializes these matrices, and both the world
                // and native writers validate before publishing.
                auto& current=transforms.at((object-frame_base)/64);
                if(std::memcmp(next.data(),current.data(),sizeof(float)*next.size())==0)return object;
                for(auto value:next)Require(std::isfinite(value),"invalid native distance matrix");
                current=next;
            }
        }
        return object;
    }
#if !PAL4_DISTANCE_TRACE && !PAL4_DISTANCE_HASH_MEMORY
    auto CameraReader8450(){
        // ReadWord(engine_base) and ReadWord(camera_base+4) are constants
        // here. The camera getter remains live, after CalculatePosition.
        ObjectTransform(camera_matrix);
        return [this](unsigned component){return camera[component];};
    }
#endif
    std::array<float,3> CalculatePosition(unsigned center,unsigned transform) override {
        Require(bindings && transform>=frame_base && (transform-frame_base)%64==0,"invalid distance frame");
        const auto& matrix=transforms.at((transform-frame_base)/64);
        Require(center>=atomic_base+28 && (center-atomic_base-28)%128==0,"invalid distance center observation");
        const auto index=(center-atomic_base-28)/128;
        auto& sample=center_samples.at(index);
        // Each clump's sphere and its frame binding were copied at Bind.
        // Camera, plugin flags, material writes and callbacks are still live.
        if(world_snapshot && sample.reusable){
            sample.frame=frames;
            return std::bit_cast<std::array<float,3>>(sample.bits);
        }
        const auto& words=slots.at(index).words;
        const std::array<float,3> point{std::bit_cast<float>(words.Read(28)),std::bit_cast<float>(words.Read(32)),std::bit_cast<float>(words.Read(36))};
        const auto result=rw_math::TransformPoint(matrix,point);
        sample={std::bit_cast<std::array<unsigned,3>>(result),frames,world_snapshot};
        return result;
    }
    double ApproximateMagnitude(const std::array<float,3>& delta) override{
        return last_distance=pal4::NativeGameApproximateMagnitude(delta);
    }
    std::int32_t FloatToLong(double value) override{Require(std::isfinite(value) && value>=0 && value<256,"invalid distance intensity");return static_cast<std::int32_t>(value);}
    void InvokeCallback(unsigned callback,unsigned atomic) override {
        Require(callback==1 && bindings,"invalid distance render callback");++callbacks;
#if PAL4_DISTANCE_TRACE
        events.push_back({'c',atomic,callback});
#endif
        const auto index=(atomic-atomic_base)/128;
        const auto& render_bindings=*this->bindings;
        const auto& range=slots.at(index);
        for(std::size_t j=0;j<range.count;++j) {
            const auto i=draw_indices[range.first+j];
            auto& draw=draws[i];
            if(world_snapshot && !draw.visible)shown.push_back(i);
            draw.visible=true;
            const auto slot=render_bindings.draws[i].material_slot;
            const auto geometry=render_bindings.atomics[index].geometry;
#if PAL4_DISTANCE_TRACE || PAL4_DISTANCE_HASH_MEMORY
            draw.modulate_material=(ReadWord(Geometry(geometry)+8)&0x40u)!=0;
            const auto rgba=ReadWord(Material(render_bindings.geometry_materials[geometry][slot])+4);
#else
            draw.modulate_material=(*geometry_flags.at(geometry)&0x40u)!=0;
            const auto rgba=*material_colors.at(render_bindings.geometry_materials[geometry][slot]);
#endif
            if(rgba==0xffffffffu)draw.color={1,1,1,1};
            else {
                for(unsigned c=0;c<4;++c)draw.color[c]=float((rgba>>(8*c))&255u)/255.f;
                if(draw.color[3]<1)++faded;
            }
        }
    }
    void Bind(const Actor& value) {
        Require(value.render_bindings.has_value(),"distance plugin requires original render bindings");
        Require(value.render_bindings->draws.size()==value.mesh.draws.size(),"invalid distance draw count");
        Bind(*value.render_bindings,value.atomic_spheres,value.frames.size());
    }
    void Bind(const ClumpDistanceSource& value) {
        Bind(value.bindings,value.atomic_spheres,value.world_frames.size());
        world_clump=true;
        shown.reserve(draws.size());
    }
    void Bind(const ActorRenderBindings& data,std::span<const ActorAtomicSphere> bounds,std::size_t source_frame_count) {
        bindings=&data;spheres=bounds;frame_count=source_frame_count;const auto& render_bindings=data;
        Require(render_bindings.atomics.size()==spheres.size(),"invalid distance atomic bounds");
        Require(spheres.size()<=(frame_base-atomic_base)/128 && source_frame_count<=(geometry_base-frame_base)/64 &&
            render_bindings.geometry_materials.size()<=(material_base-geometry_base)/64 && render_bindings.materials.size()<=(list_base-material_base)/8,
            "distance source exceeds bounded handle view");
        slots.reserve(spheres.size());center_samples.resize(spheres.size());
        has_geometry_flags=render_bindings.geometry_flags.size()==render_bindings.geometry_materials.size();
        Require(render_bindings.geometry_flags.empty() || has_geometry_flags,"invalid distance geometry flags");
        draws.resize(render_bindings.draws.size());
#if !PAL4_DISTANCE_TRACE && !PAL4_DISTANCE_HASH_MEMORY
        material_colors.reserve(render_bindings.materials.size());
        geometry_flags.reserve(render_bindings.geometry_materials.size());
#endif
        for(unsigned i=0;i<render_bindings.materials.size();++i){
            [[maybe_unused]] const auto& color=BindWord(Material(i)+4,std::bit_cast<unsigned>(render_bindings.materials[i]));
#if !PAL4_DISTANCE_TRACE && !PAL4_DISTANCE_HASH_MEMORY
            material_colors.push_back(&color);
#endif
        }
        unsigned next_list=list_base;
        for(unsigned i=0;i<render_bindings.geometry_materials.size();++i) {
            [[maybe_unused]] const auto& flags=BindWord(Geometry(i)+8,has_geometry_flags?render_bindings.geometry_flags[i]:0);
#if !PAL4_DISTANCE_TRACE && !PAL4_DISTANCE_HASH_MEMORY
            geometry_flags.push_back(&flags);
#endif
            BindWord(Geometry(i)+32,next_list);
            BindWord(Geometry(i)+36,static_cast<unsigned>(render_bindings.geometry_materials[i].size()));
            for(auto material:render_bindings.geometry_materials[i]){Require(material<render_bindings.materials.size(),"invalid distance material");BindWord(next_list,Material(material));next_list+=4;}
        }
        for(unsigned i=0;i<render_bindings.atomics.size();++i) {
            const auto& atomic=render_bindings.atomics[i];const auto& sphere=spheres[i];
            Require(atomic.geometry<render_bindings.geometry_materials.size() && sphere.frame<frame_count,"invalid distance geometry/frame");
            BindWord(Atomic(i)+4,Frame(sphere.frame));BindWord(Atomic(i)+24,Geometry(atomic.geometry));
            BindWord(Atomic(i)+72,1);BindWord(Atomic(i)+76,0);
            for(unsigned c=0;c<4;++c)BindWord(Atomic(i)+28+4*c,std::bit_cast<unsigned>(sphere.sphere[c]));
            for(unsigned c=0;c<3;++c)BindWord(Atomic(i)+96+4*c,0);
            (void)pal4::RwPlugin8450::AtomicConstruct(Atomic(i),layout,*this);
#if PAL4_DISTANCE_TRACE || PAL4_DISTANCE_HASH_MEMORY
            slots.push_back({{Atomic(i),*this}});
#else
            slots.push_back({memory.BindAtomic(Atomic(i))});
#endif
        }
        // One allocation per clump instead of hundreds of tiny vectors.
        // Reverse scatter from exclusive ends retains original draw order,
        // including interleaved BinMeshes and Atomics with no draws.
        draw_indices.resize(render_bindings.draws.size());
        for(const auto& draw:render_bindings.draws){
            Require(draw.atomic<slots.size() && draw.material_slot<render_bindings.geometry_materials[render_bindings.atomics[draw.atomic].geometry].size(),"invalid distance draw");
            ++slots[draw.atomic].count;
        }
        std::size_t end=0;
        for(auto& slot:slots){end+=slot.count;slot.first=end;}
        for(auto i=draw_indices.size();i>0;--i)
            draw_indices[--slots[render_bindings.draws[i-1].atomic].first]=i-1;
        (void)pal4::RwPlugin8450::ProcessClump(clump,*this);
    }
};
}
struct DistanceOptimization::Impl {EngineWords state;Runtime runtime{state};};
DistanceOptimization::DistanceOptimization():impl_(std::make_unique<Impl>()) {
    (void)pal4::RwPlugin8450::EngineConstruct(engine_base,layout,impl_->runtime);
    SetScaleOption(pal4::GlobalDataSettings::DefaultState().words[3]);
}
DistanceOptimization::~DistanceOptimization()=default;
void DistanceOptimization::SetEnabled(bool enabled){(void)pal4::ScriptCameraDistanceOptimization::Set(enabled,impl_->runtime);++impl_->state.changes;}
void DistanceOptimization::SetScaleOption(unsigned option){
    impl_->state.scale=option;
    const float limit=pal4::GlobalDataSettings::ScaleDistance(option)*quality::objectMultiplier(impl_->state.multiplier);
    (void)pal4::RwPlugin8450::SetEngineFloat(limit,layout,impl_->runtime);
}
void DistanceOptimization::SetRenderMultiplier(unsigned multiplier){
    impl_->state.multiplier=multiplier>=1 && multiplier<=8 ? multiplier : 1;
    SetScaleOption(impl_->state.scale);
}
bool DistanceOptimization::Enabled() const{return impl_->state.words[1]!=0;}
float DistanceOptimization::Threshold() const{return std::bit_cast<float>(impl_->state.words[0]);}
void DistanceOptimization::WriteReport(std::ostream& out) const{out<<"{\"enabled\":"<<(Enabled()?"true":"false")<<",\"threshold\":"<<Threshold()<<",\"scale_option\":"<<impl_->state.scale<<",\"changes\":"<<impl_->state.changes<<'}';}
struct AtomicDistanceInstance::Impl {Runtime runtime;template<class T>Impl(const T& source,EngineWords& state):runtime(state){runtime.Bind(source);}};
AtomicDistanceInstance::AtomicDistanceInstance(const Actor& actor,DistanceOptimization& engine):impl_(std::make_unique<Impl>(actor,engine.impl_->state)){}
AtomicDistanceInstance::AtomicDistanceInstance(const ClumpDistanceSource& source,DistanceOptimization& engine):impl_(std::make_unique<Impl>(source,engine.impl_->state)){}
AtomicDistanceInstance::~AtomicDistanceInstance()=default;
void AtomicDistanceInstance::BeginWorldFrame(std::span<const Matrix> frames,std::array<float,3> camera) {
    auto& r=impl_->runtime;Require(!r.active_atomic,"reentrant distance frame");Require(frames.size()==r.frame_count,"distance pose frame count mismatch");
#if PAL4_DISTANCE_TRACE
    r.events.clear();
#endif
    for(auto v:camera)Require(std::isfinite(v),"invalid distance camera");
    // Compare the complete, previously validated float representation, not a
    // source pointer. A single changed bit invalidates all cached centers.
    if(!r.world_snapshot || (!frames.empty() && std::memcmp(frames.data(),r.transforms.data(),frames.size_bytes())!=0)){
        for(const auto& frame:frames)for(auto v:frame)Require(std::isfinite(v),"invalid distance pose");
        r.transforms.assign(frames.begin(),frames.end());
        if(r.world_clump)for(auto& sample:r.center_samples)sample.reusable=false;
    }
    if(r.world_snapshot){
        for(auto i:r.shown)r.draws[i].visible=false;
    }else for(auto& draw:r.draws)draw.visible=false;
    r.shown.clear();r.world_snapshot=r.world_clump;
    r.camera=camera;r.direct_atomics=false;
    r.callbacks=r.culled=r.faded=0;++r.frames;
}
namespace {
std::span<const DrawAppearance> EvaluateAtomicCallback(Runtime& r,std::size_t index,bool render_enabled){
    Require(index<r.bindings->atomics.size() && r.transforms.size()==r.frame_count,"distance Atomic evaluated before its frame");
    if(render_enabled){
        const auto atomic=Atomic(static_cast<unsigned>(index));
        const auto& words=r.slots.at(index).words;
        const auto callback=words.Read(72);const auto before=r.callbacks;
#if PAL4_DISTANCE_TRACE
        r.events.push_back({'d',atomic,callback});
#endif
        if(callback==r.RenderCallbackAddress()){
            (void)pal4::detail::RenderAtomic8450(atomic,layout,r,words);
            // 8450 also marks fully opaque objects for collision and interaction.
            // Extending visibility must not extend that original gameplay gate.
            if(r.engine.words[1]){
                r.center_samples[index].render_only=quality::objectMultiplier(r.engine.multiplier)>1 &&
                    pal4::GlobalDataSettings::ScaleDistance(r.engine.scale)-r.last_distance<=50.0;
            }
        }
        else if(callback==r.DefaultRenderCallbackAddress())r.InvokeCallback(callback,atomic);
        else throw std::logic_error("unbound atomic render callback");
        if(r.callbacks==before)++r.culled;
    }
    return r.draws;
}
}
std::span<const DrawAppearance> AtomicDistanceInstance::EvaluateAtomic(std::size_t index) {
    auto& r=impl_->runtime;Require(!r.direct_atomics&&!r.active_atomic,"world distance call during native Atomic frame");
    Require(index<r.bindings->atomics.size(),"distance Atomic index exceeds source");
#if defined(__SWITCH__) && !PAL4_DISTANCE_TRACE && !PAL4_DISTANCE_HASH_MEMORY
    // Prefetch only bound page storage, never a frame getter or material.
    // Traversal can skip culled indices without changing callback order.
    if(r.world_snapshot && index+8<r.slots.size()){
        const auto* words=r.slots[index+8].words.base;
        __builtin_prefetch(words+1);
        __builtin_prefetch(words+18);
        __builtin_prefetch(&r.center_samples[index+8]);
    }
#endif
    return EvaluateAtomicCallback(r,index,(r.bindings->atomics[index].flags&4u)!=0);
}
void AtomicDistanceInstance::BeginAtomicFrame(){
    auto& r=impl_->runtime;Require(!r.active_atomic,"reentrant native distance frame");
#if PAL4_DISTANCE_TRACE
    r.events.clear();
#endif
    r.transforms.resize(r.frame_count);r.direct_atomics=true;r.world_snapshot=false;
    for(auto& draw:r.draws)draw.visible=false;
    r.callbacks=r.culled=r.faded=0;++r.frames;
}
std::span<const DrawAppearance> AtomicDistanceInstance::EvaluateAtomic(const ActorAtomicContext& context){
    auto& r=impl_->runtime;
    Require(r.direct_atomics&&!r.active_atomic&&context.atomic<r.spheres.size()&&context.world_matrix&&context.camera_position,"invalid native distance callback");
    r.active_atomic=&context;
    struct Guard {Runtime& runtime;~Guard(){runtime.active_atomic=nullptr;}} guard{r};
    // The real renderer already selected the current native render flag;
    // source flags are load-time facts and must not override that decision.
    return EvaluateAtomicCallback(r,context.atomic,true);
}
std::span<const DrawAppearance> AtomicDistanceInstance::Appearance()const{return impl_->runtime.draws;}
std::span<const DrawAppearance> AtomicDistanceInstance::Evaluate(std::span<const Matrix> frames,const Matrix& model,std::array<float,3> camera) {
    auto& r=impl_->runtime;Require(frames.size()==r.frame_count,"distance pose frame count mismatch");
    for(auto v:model)Require(std::isfinite(v),"invalid distance model");
    std::vector<Matrix> transforms;transforms.reserve(frames.size());
    for(const auto& frame:frames){for(auto v:frame)Require(std::isfinite(v),"invalid distance pose");transforms.push_back(Multiply(model,frame));}
    BeginWorldFrame(transforms,camera);
    for(std::size_t i=0;i<r.bindings->atomics.size();++i)(void)EvaluateAtomic(i);
    return r.draws;
}
bool AtomicDistanceInstance::CollisionAllowed(std::size_t atomic) const {
    auto& r=impl_->runtime;Require(atomic<r.spheres.size(),"invalid collision Atomic index");
    return pal4::RwPlugin8450::QueryDirect(Atomic(static_cast<unsigned>(atomic)),layout,r)!=0 &&
           !r.center_samples[atomic].render_only;
}
void AtomicDistanceInstance::SetMaterialRgba(std::uint32_t rgba) {
    auto& r=impl_->runtime;
    Require(r.has_geometry_flags,"material fade requires original geometry flags");
    (void)pal4::GameWorldMaterialOperations::SetClumpFlags(clump,rgba,r);
}
bool AtomicDistanceInstance::SupportsMaterialFade() const noexcept{return impl_->runtime.has_geometry_flags;}
std::uint32_t AtomicDistanceInstance::GeometryFlags(std::size_t geometry) const {
    auto& r=impl_->runtime;Require(r.has_geometry_flags && geometry<r.bindings->geometry_flags.size(),"invalid geometry flags query");
    return r.ReadWord(Geometry(static_cast<unsigned>(geometry))+8);
}
std::uint32_t AtomicDistanceInstance::MaterialRgba(std::size_t material) const {
    auto& r=impl_->runtime;Require(material<r.bindings->materials.size(),"invalid material color query");
    return r.ReadWord(Material(static_cast<unsigned>(material))+4);
}
void AtomicDistanceInstance::RegisterClump() {
    (void)pal4::RwPlugin8450::ProcessClump(clump,impl_->runtime);
}
void AtomicDistanceInstance::ResetClump() {
    (void)pal4::RwPlugin8450::ResetClump(clump,impl_->runtime);
    for(auto& sample:impl_->runtime.center_samples)sample.render_only=false;
}
void AtomicDistanceInstance::WriteReport(std::ostream& out) const {
    const auto& r=impl_->runtime;out<<"{\"frames\":"<<r.frames<<",\"atomics\":"<<r.spheres.size()<<",\"callbacks\":"<<r.callbacks<<",\"culled\":"<<r.culled<<",\"faded_draws\":"<<r.faded<<",\"draws\":[";
    for(std::size_t i=0;i<r.draws.size();++i){if(i)out<<',';out<<"{\"visible\":"<<(r.draws[i].visible?"true":"false")<<",\"rgba\":[";for(unsigned c=0;c<4;++c){if(c)out<<',';out<<r.draws[i].color[c];}out<<"]}";}out<<"],\"last_center_samples\":[";
    for(std::size_t i=0;i<r.center_samples.size();++i){if(i)out<<',';const auto& sample=r.center_samples[i];out<<"{\"frame\":"<<sample.frame<<",\"bits\":[";for(unsigned c=0;c<3;++c){if(c)out<<',';out<<sample.bits[c];}out<<"]}";}out<<']';
#if PAL4_DISTANCE_TRACE
    out<<",\"events\":[";for(std::size_t i=0;i<r.events.size();++i){if(i)out<<',';const auto& e=r.events[i];out<<"[\""<<e.kind<<"\","<<e.address<<','<<e.value<<']';}out<<']';
#endif
    out<<'}';
}
EnvironmentDistanceState::Binding::Binding(std::shared_ptr<const ClumpDistanceSource> value,DistanceOptimization& engine)
    :source(std::move(value)),instance(*source,engine){}
std::shared_ptr<EnvironmentDistanceState::Binding> EnvironmentDistanceState::Bind(
    const std::string& kind,std::shared_ptr<const ClumpDistanceSource> source) {
    Require(bool(source),"environment distance source missing");
    const auto found=bindings_.find(kind);
    if(found==bindings_.end()){
        auto next=std::make_shared<Binding>(std::move(source),engine_);bindings_.emplace(kind,next);return next;
    }
    const auto& a=*found->second->source;const auto& b=*source;
    bool equal=a.world_frames.size()==b.world_frames.size() && a.atomic_spheres.size()==b.atomic_spheres.size() && a.world_frame_flags==b.world_frame_flags;
    const auto& x=a.bindings;const auto& y=b.bindings;
    equal=equal && x.materials==y.materials && x.geometry_materials==y.geometry_materials && x.geometry_flags==y.geometry_flags && x.atomics.size()==y.atomics.size() && x.draws.size()==y.draws.size();
    for(std::size_t i=0;equal && i<a.world_frames.size();++i)
        equal=std::bit_cast<std::array<std::uint32_t,16>>(a.world_frames[i])==std::bit_cast<std::array<std::uint32_t,16>>(b.world_frames[i]);
    for(std::size_t i=0;equal && i<a.atomic_spheres.size();++i)
        equal=a.atomic_spheres[i].frame==b.atomic_spheres[i].frame && std::bit_cast<std::array<std::uint32_t,4>>(a.atomic_spheres[i].sphere)==std::bit_cast<std::array<std::uint32_t,4>>(b.atomic_spheres[i].sphere);
    for(std::size_t i=0;equal && i<x.atomics.size();++i)equal=x.atomics[i].geometry==y.atomics[i].geometry && x.atomics[i].flags==y.atomics[i].flags;
    for(std::size_t i=0;equal && i<x.draws.size();++i)equal=x.draws[i].atomic==y.draws[i].atomic && x.draws[i].material_slot==y.draws[i].material_slot;
    Require(equal,"environment distance source changed during GPU recreation");return found->second;
}
}
