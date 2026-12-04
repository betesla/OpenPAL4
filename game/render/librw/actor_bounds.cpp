#include "actor_bounds.h"
#include "core/effects/atomic_position_updater.h"
#include "core/effects/atomic_bounding_box_builder.h"
#include "core/resources/game_resource_manager.h"
#include "core/compat/rw_math_compat.h"
#include <rw.h>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace pal4::graphics {
namespace {
void Need(bool value){if(!value)throw std::logic_error("actual Clump bounds: foreign role or invalid resource");}
portable::Matrix Numeric(const rw::Matrix& m){return {m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1};}
AtomicMatrix Encode(const rw::Matrix& m){
    auto out=std::bit_cast<AtomicMatrix>(Numeric(m));out[3]=m.flags;out[7]=out[11]=out[15]=0;return out;
}
rw::Matrix Decode(const AtomicMatrix& in){
    rw::Matrix out{};const auto value=[&](unsigned i){return std::bit_cast<float>(in[i]);};
    out.right={value(0),value(1),value(2)};out.up={value(4),value(5),value(6)};out.at={value(8),value(9),value(10)};out.pos={value(12),value(13),value(14)};out.flags=in[3];return out;
}
// Only maps original game callback roles to actual librw-owned resources. The
// box/sphere traversal/merge algorithm remains in the shared game functions.
class Bounds final:public IAtomicPositionRuntime,public IAtomicBoundingBoxRuntime {
    rw::Frame& root_;rw::Atomic* atomic_{};
    rw::Matrix atomicTransform_{},rootTransform_{};
    std::vector<portable::rw_math::Vector3> transformed_;
    rw::BBox nativeBox_{};
    bool allocated_{};
    static constexpr std::uint32_t atomic=0x1000,geometry=0x2000,morph=0x3000,vertices=0x4000,
        rootFrame=0x5000,atomicFrame=0x6000,rootMatrix=0x7000,atomicMatrix=0x8000,temporary=0x9000,box=0xa000,sphere=0xb000,clump=0xc000;
    const rw::Matrix& Matrix(std::uint32_t role){if(role==rootMatrix)return rootTransform_;Need(role==atomicMatrix);return atomicTransform_;}
public:
    portable::ActorLocalBox outputBox;
    std::array<float,4> outputSphere{};
    explicit Bounds(rw::Frame& root):root_(root){}
    void Reset(){
        const auto limit=std::numeric_limits<float>::max();outputBox={{-limit,-limit,-limit},{limit,limit,limit}};outputSphere={};
        nativeBox_.sup={-limit,-limit,-limit};nativeBox_.inf={limit,limit,limit};
    }
    void Select(rw::Atomic& value){
        Need(!allocated_&&value.getFrame()&&value.geometry&&value.geometry->numMorphTargets>=1&&value.geometry->numVertices>0&&value.geometry->morphTargets[0].vertices);
        atomic_=&value;
    }
    void QueryBox(bool direct){
        (void)AtomicBoundingBoxBuilder::ProcessBoundingBox(atomic,direct?1:0,box,*this);
    }
    void QuerySphere(bool direct,std::uint32_t& initial){
        (void)AtomicPositionUpdater::ProcessBoundingSphere(atomic,direct?1:0,initial,sphere,*this);
    }
    std::uint32_t ReadWord(std::uint32_t p)override{
        Need(atomic_!=nullptr);
        if(p==atomic+24)return geometry;
        if(p==geometry+20)return static_cast<std::uint32_t>(atomic_->geometry->numVertices);
        if(p==geometry+92)return morph;
        if(p==morph+20)return vertices;
        // librw has no morph interpolator; the actual Atomic already owns the
        // resolved base-morph sphere. This is the same current capability used
        // by its native renderer/collision path, not emulated morph animation.
        if(p==atomic+76)return 0;
        if(p==atomic+4)return atomicFrame;
        if(p==atomic+60)return clump;
        if(p==clump+4)return rootFrame;
        if(p>=atomic+28&&p<=atomic+40&&p%4==0){const auto& s=atomic_->boundingSphere;const std::array values{s.center.x,s.center.y,s.center.z,s.radius};return std::bit_cast<std::uint32_t>(values[(p-atomic-28)/4]);}
        if(p>=sphere&&p<sphere+16&&p%4==0)return std::bit_cast<std::uint32_t>(outputSphere[(p-sphere)/4]);
        if(p>=rootMatrix&&p<rootMatrix+64&&p%4==0)return Encode(rootTransform_)[(p-rootMatrix)/4];
        if(p>=atomicMatrix&&p<atomicMatrix+64&&p%4==0)return Encode(atomicTransform_)[(p-atomicMatrix)/4];
        throw std::logic_error("actual Clump bounds: unknown field");
    }
    void WriteWord(std::uint32_t p,std::uint32_t value)override{Need(p>=sphere&&p<sphere+16&&p%4==0);outputSphere[(p-sphere)/4]=std::bit_cast<float>(value);}
    std::uint32_t GetObjectTransform(std::uint32_t frame)override{
        if(frame==rootFrame){rootTransform_=*root_.getLTM();return rootMatrix;}
        Need(frame==atomicFrame&&atomic_);atomicTransform_=*atomic_->getFrame()->getLTM();return atomicMatrix;
    }
    void SetupTransformMatrix(AtomicMatrix& out,std::uint32_t role)override{
        const auto& matrix=Matrix(role);const auto inverse=portable::rw_math::Inverse(Numeric(matrix),matrix.flags);Need(inverse.has_value());
        auto encoded=std::bit_cast<AtomicMatrix>(inverse->matrix);encoded[3]=inverse->flags;encoded[7]=encoded[11]=encoded[15]=0;out=encoded;
    }
    void MultiplyMatrices(AtomicMatrix& out,std::uint32_t role,const AtomicMatrix& parent)override{
        const auto other=Decode(parent);rw::Matrix result;rw::Matrix::mult(&result,&Matrix(role),&other);out=Encode(result);
    }
    void TransformSphere(AtomicSphere& value,const AtomicMatrix& transform)override{
        const auto point=portable::rw_math::TransformPoint(Numeric(Decode(transform)),{value[0],value[1],value[2]});
        for(unsigned i=0;i<3;++i)value[i]=point[i];
    }
    float Length(const AtomicVector3& value)override{return portable::rw_math::Length(value);}
    std::uint32_t Allocate(std::uint32_t bytes,std::uint32_t flags)override{
        Need(atomic_&&!allocated_&&!flags&&bytes==static_cast<std::uint32_t>(atomic_->geometry->numVertices)*12);transformed_.resize(bytes/12);allocated_=true;return temporary;
    }
    void Free(std::uint32_t p)override{Need(p==temporary&&allocated_);allocated_=false;transformed_.clear();}
    void TransformPoints(std::uint32_t to,std::uint32_t from,std::int32_t count,const AtomicMatrix& transform)override{
        Need(to==temporary&&from==vertices&&allocated_&&count==atomic_->geometry->numVertices);const auto matrix=Numeric(Decode(transform));
        const auto* input=atomic_->geometry->morphTargets[0].vertices;
        for(int i=0;i<count;++i)transformed_[i]=portable::rw_math::TransformPoint(matrix,{input[i].x,input[i].y,input[i].z});
    }
    void AddPoint(std::uint32_t to,std::uint32_t p)override{
        Need(to==box&&allocated_&&p>=temporary&&(p-temporary)%12==0&&(p-temporary)/12<transformed_.size());
        const auto& value=transformed_[(p-temporary)/12];
        for(float component:value)Need(std::isfinite(component));
        rw::V3d point{value[0],value[1],value[2]};nativeBox_.addPoint(&point);
        outputBox={{nativeBox_.sup.x,nativeBox_.sup.y,nativeBox_.sup.z},{nativeBox_.inf.x,nativeBox_.inf.y,nativeBox_.inf.z}};
    }
    void ResyncInterpolatedSphere(std::uint32_t)override{throw std::logic_error("morph interpolator not supported by native Clump");}
    bool UseDirectTransform()override{throw std::logic_error("actual bounds require explicit transform mode");}
    bool UseSecondaryDirectTransform()override{throw std::logic_error("actual bounds require explicit transform mode");}
    bool IsInitialSphere()override{throw std::logic_error("actual bounds require explicit initial flag");}
    void ClearInitialSphere()override{throw std::logic_error("actual bounds require explicit initial flag");}
    void CalculatePosition(std::uint32_t,std::uint32_t,std::uint32_t)override{throw std::logic_error("actual bounds do not update actor record");}
};
class Resource final:public GameResourceManagerRuntimeStub {
    std::span<rw::Atomic* const> atomics_;rw::Frame& root_;GameResourceManager& output_;Bounds bounds_;
    void Select(rw::Atomic* atomic){Need(atomic&&atomic->clump&&atomic->clump->getFrame()==&root_);bounds_.Select(*atomic);}
public:
    Resource(std::span<rw::Atomic* const> atomics,rw::Frame& root,GameResourceManager& output):atomics_(atomics),root_(root),output_(output),bounds_(root){}
    void ProcessAtomicBounds(std::uint32_t clump,std::uint32_t mode,std::uint32_t* out)override{
        Need(clump==1&&mode<2&&out==output_.words.data()+(mode?66:60));bounds_.Reset();
        for(auto* atomic:atomics_){Select(atomic);bounds_.QueryBox(mode!=0);}
        for(unsigned i=0;i<3;++i){out[i]=std::bit_cast<std::uint32_t>(bounds_.outputBox.maximum[i]);out[3+i]=std::bit_cast<std::uint32_t>(bounds_.outputBox.minimum[i]);}
    }
    std::uint32_t ProcessAtomicBounds2(std::uint32_t clump,std::uint32_t mode,std::uint32_t initial,std::uint32_t* out)override{
        Need(clump==1&&mode<2&&initial==1&&out==output_.words.data()+(mode?56:52));bounds_.Reset();
        for(auto* atomic:atomics_){Select(atomic);bounds_.QuerySphere(mode!=0,initial);}
        for(unsigned i=0;i<4;++i){Need(std::isfinite(bounds_.outputSphere[i]));out[i]=std::bit_cast<std::uint32_t>(bounds_.outputSphere[i]);}
        Need(bounds_.outputSphere[3]>=0);return clump;
    }
};
}
portable::ActorResourceBounds CalculateLibrwActorBounds(std::span<rw::Atomic* const> atomics,rw::Frame& root){
    Need(!atomics.empty());GameResourceManager output;output.words[5]=1;
    // The original game policy chooses complete local/world box and sphere
    // traversal order. This transient numeric result is not an actor mirror or
    // fabricated SDK allocation; role1 maps to the actual supplied Clump.
    Resource runtime(atomics,root,output);(void)output.CalculateBoundingBox(runtime);
    portable::ActorResourceBounds out;
    for(unsigned mode=0;mode<2;++mode){
        for(unsigned i=0;i<3;++i){out.boxes[mode].maximum[i]=std::bit_cast<float>(output.words[(mode?66:60)+i]);out.boxes[mode].minimum[i]=std::bit_cast<float>(output.words[(mode?69:63)+i]);}
        for(unsigned i=0;i<4;++i)out.spheres[mode][i]=std::bit_cast<float>(output.words[(mode?56:52)+i]);
    }
    return out;
}
portable::ActorLocalBox CalculateLibrwActorBox(std::span<rw::Atomic* const> atomics,rw::Frame& root,std::uint32_t mode){
    Need(!atomics.empty()&&mode<2);GameResourceManager output;output.words[5]=1;
    Resource runtime(atomics,root,output);const auto offset=mode?66u:60u;
    runtime.ProcessAtomicBounds(1,mode,output.words.data()+offset);
    portable::ActorLocalBox box;
    for(unsigned i=0;i<3;++i){box.maximum[i]=std::bit_cast<float>(output.words[offset+i]);box.minimum[i]=std::bit_cast<float>(output.words[offset+3+i]);}
    return box;
}
std::array<float,4> CalculateLibrwActorSphere(std::span<rw::Atomic* const> atomics,rw::Frame& root,std::uint32_t mode){
    Need(!atomics.empty()&&mode<2);GameResourceManager output;output.words[5]=1;
    Resource runtime(atomics,root,output);const auto offset=mode?56u:52u;
    (void)runtime.ProcessAtomicBounds2(1,mode,1,output.words.data()+offset);
    std::array<float,4> sphere;for(unsigned i=0;i<4;++i)sphere[i]=std::bit_cast<float>(output.words[offset+i]);
    return sphere;
}
}
