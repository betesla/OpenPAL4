#include "core/characters/actor_resource_pose.h"
#include "core/compat/rw_math_compat.h"
#include "core/resources/game_resource_frame_view.h"
#include <bit>
#include <cmath>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Need(bool ok,const char* reason){if(!ok)throw std::logic_error(reason);}
GameResourceFrameView View(std::span<std::uint32_t> words){Need(words.size()==92,"actor pose requires canonical resource prefix");return GameResourceFrameView(words.first<92>());}
Matrix Numeric(const ActorMatrixState& m){Matrix out{};unsigned i{};for(unsigned c:{0u,4u,8u,12u})for(unsigned r=0;r<3;++r)out[c+r]=std::bit_cast<float>(m.components[i++]);out[15]=1;return out;}
}
struct ActorResourcePose::Impl final:IGameResourcePoseRuntime {
    GameResourceFrameView resource;std::shared_ptr<ActorRenderer> main;ActorRootConsumer root;
    ActorSecondaryRootServices secondary;const std::uint32_t identity;bool initialized{},busy{},failed{};
    Impl(std::span<std::uint32_t> state,std::shared_ptr<ActorRenderer> actor,ActorRootConsumer consume,ActorSecondaryRootServices other)
        :resource(View(state)),main(std::move(actor)),root(std::move(consume)),secondary(std::move(other)),identity(resource.words[5]){
        Need(main&&root&&identity,"actor pose requires actual loaded main/root producer");
    }
    void Validate()const{Need(!failed&&resource.words[5]==identity,"actor pose resource retired, replaced or failed");}
    struct Guard{bool& busy;explicit Guard(bool& value):busy(value){Need(!busy,"actor resource pose reentry");busy=true;}~Guard(){busy=false;}};
    void Emit(const ActorRootEvent& event){const auto actual=root(event);Need(std::bit_cast<std::array<std::uint32_t,16>>(actual)==std::bit_cast<std::array<std::uint32_t,16>>(main->BorrowCurrentPose().root),"root producer does not update the actual main resource");}
    std::uint32_t ClumpFrame(std::uint32_t clump)override{
        if(clump==identity)return 1;
        Need(resource.words[12]&&clump==resource.words[12]&&secondary.set_transform&&secondary.update_objects,"secondary root owner unavailable");return 2;
    }
    void FrameSetIdentity(std::uint32_t frame)override{Need(frame==1,"foreign main root");Emit({ActorRootOperation::identity});}
    void FrameScale(std::uint32_t frame,const float* v,std::uint32_t combine)override{Need(frame==1&&v&&(combine==0||combine==2),"foreign root scale");Emit({ActorRootOperation::scale,{v[0],v[1],v[2]},0,0,static_cast<ActorRootCombine>(combine)});}
    void FrameRotate(std::uint32_t frame,std::uint32_t axis,float angle,std::uint32_t combine)override{
        const unsigned index=axis==0x84b870?0:axis==0x84b87c?1:axis==0x84b888?2:3;Need(frame==1&&index<3&&(combine==0||combine==2),"foreign root rotation");Emit({ActorRootOperation::rotate,{},index,angle,static_cast<ActorRootCombine>(combine)});
    }
    void FrameTranslate(std::uint32_t frame,const float* v,std::uint32_t combine)override{Need(frame==1&&v&&combine==2,"foreign root translation");Emit({ActorRootOperation::translate,{v[0],v[1],v[2]},0,0,static_cast<ActorRootCombine>(combine)});}
    void FrameUpdateObjects(std::uint32_t frame)override{
        if(frame==1){Emit({ActorRootOperation::update_objects});return;}
        Need(frame==2&&secondary.update_objects,"secondary update owner unavailable");secondary.update_objects();
    }
    std::uint32_t ObjectTransform(std::uint32_t frame)override{Need(frame==1,"foreign root transform query");return 1;}
    void ApplyDialogTransform(std::uint32_t frame,std::uint32_t transform,std::uint32_t combine)override{
        Need(frame==2&&transform==1&&combine==0&&secondary.set_transform,"secondary transform owner unavailable");secondary.set_transform(main->ResourceRootTransform());
    }
    void TransformPoints(ResourceCorners& corners,std::uint32_t transform)override{
        Need(transform==1,"foreign corner transform");const auto matrix=Numeric(main->ResourceRootTransform());for(auto& p:corners){const auto out=rw_math::TransformPoint(matrix,{p.x,p.y,p.z});p={out[0],out[1],out[2]};}
    }
    void CalculateBBox(std::uint32_t* output,const ResourceCorners& corners)override{
        Need(output==resource.words.data()+66,"foreign canonical box destination");std::array<std::array<float,3>,8> points;for(unsigned i=0;i<8;++i)points[i]={corners[i].x,corners[i].y,corners[i].z};const auto box=main->ResourceBoxFromPoints(points);
        for(unsigned i=0;i<3;++i){output[i]=std::bit_cast<std::uint32_t>(box.maximum[i]);output[3+i]=std::bit_cast<std::uint32_t>(box.minimum[i]);}
    }
    std::uint32_t CalculateCameraPosition(std::uint32_t* output,std::uint32_t* source,std::uint32_t frame)override{
        Need(frame==1&&output==resource.words.data()+56&&source==resource.words.data()+52,"foreign canonical sphere transform");const auto out=rw_math::TransformPoint(Numeric(main->ResourceRootTransform()),{std::bit_cast<float>(source[0]),std::bit_cast<float>(source[1]),std::bit_cast<float>(source[2])});
        for(unsigned i=0;i<3;++i)output[i]=std::bit_cast<std::uint32_t>(out[i]);
        return 0;
    }
    void ProcessAtomicBounds(std::uint32_t clump,std::uint32_t mode,std::uint32_t* output)override{
        Need(clump==identity && mode<2 && output==resource.words.data()+(mode?66:60),"foreign actor resource box");
        const auto box=main->CalculateResourceBox(mode);
        for(unsigned i=0;i<3;++i){output[i]=std::bit_cast<std::uint32_t>(box.maximum[i]);output[3+i]=std::bit_cast<std::uint32_t>(box.minimum[i]);}
    }
    std::uint32_t ProcessAtomicBounds2(std::uint32_t clump,std::uint32_t mode,std::uint32_t initial,std::uint32_t* output)override{
        Need(clump==identity && mode<2 && initial==1 && output==resource.words.data()+(mode?56:52),"foreign actor resource sphere");
        const auto sphere=main->CalculateResourceSphere(mode);
        for(unsigned i=0;i<4;++i)output[i]=std::bit_cast<std::uint32_t>(sphere[i]);
        return clump;
    }
    void Initialize(){
        Validate();Need(!initialized&&!resource.words[9]&&!resource.words[12]&&!resource.words[13],"actor pose initialization must precede animation/shadow loading");Guard guard(busy);
        try{
            Need(resource.words[0]!=0,"actor resource prefix was not constructed");
            for(unsigned i=46;i<52;++i)Need(resource.words[i]==0x3f800000,"constructed actor scale not initialized");
            const auto checkpoint=main->CaptureRuntimeState();
            for(const auto& interpolator:checkpoint.native.interpolators)Need(!interpolator.has_value(),"resource initialization after animation selection");
            const auto bounds=main->CalculateResourceBounds();
            for(unsigned mode=0;mode<2;++mode){for(unsigned i=0;i<4;++i)resource.words[(mode?56:52)+i]=std::bit_cast<std::uint32_t>(bounds.spheres[mode][i]);for(unsigned i=0;i<3;++i){resource.words[(mode?66:60)+i]=std::bit_cast<std::uint32_t>(bounds.boxes[mode].maximum[i]);resource.words[(mode?69:63)+i]=std::bit_cast<std::uint32_t>(bounds.boxes[mode].minimum[i]);}}
            resource.FinalizeClumpLoad(*this);initialized=true;
        }catch(...){failed=true;throw;}
    }
    void Move(std::array<float,3> value,bool relative,bool rotate){
        Validate();Need(initialized,"actor resource pose not initialized");for(float v:value)Need(std::isfinite(v),"nonfinite actor resource transform");Guard guard(busy);
        try{const ResourceVec3 input{value[0],value[1],value[2]};if(rotate)resource.UpdateClumpRotation(input,relative,*this);else(void)resource.UpdateClumpTransform(input,relative,*this);}
        catch(...){failed=true;throw;}
    }
    void AdoptRestored(bool coordinatedSecondary){
        Validate();Need(!initialized&&!busy&&resource.words[0]&&resource.words[9],"actor pose restore needs a loaded canonical resource");
        if(coordinatedSecondary)Need(resource.words[12]&&resource.words[13]&&secondary.set_transform&&secondary.update_objects,"actor pose restore requires actual coordinated secondary services");
        else Need(!resource.words[12]&&!resource.words[13],"actor pose restore requires coordinated secondary/shadow owners");
        for(unsigned i=40;i<72;++i)Need(std::isfinite(std::bit_cast<float>(resource.words[i])),"nonfinite restored actor resource");
        // The scene owner compares the complete native checkpoint before this
        // handoff. Borrowing here must not synchronize cached LTM or animation.
        (void)main->BorrowCurrentPose();initialized=true;
    }
};
ActorResourcePose::ActorResourcePose(std::span<std::uint32_t> state,std::shared_ptr<ActorRenderer> main,ActorRootConsumer root,ActorSecondaryRootServices secondary):impl_(std::make_unique<Impl>(state,std::move(main),std::move(root),std::move(secondary))){}
ActorResourcePose::~ActorResourcePose()=default;
void ActorResourcePose::Initialize(){impl_->Initialize();}
void ActorResourcePose::AdoptRestored(){impl_->AdoptRestored(false);}
void ActorResourcePose::AdoptRestoredWithSecondary(){impl_->AdoptRestored(true);}
void ActorResourcePose::Position(std::array<float,3> value,bool relative){impl_->Move(value,relative,false);}
void ActorResourcePose::Rotation(std::array<float,3> value,bool relative){impl_->Move(value,relative,true);}
void ActorResourcePose::Scale(std::array<float,3> value,bool relative){
    auto& p=*impl_;p.Validate();Need(p.initialized,"actor resource pose not initialized");
    for(float v:value)Need(std::isfinite(v),"nonfinite actor resource scale");
    Impl::Guard guard(p.busy);
    try{p.resource.UpdateClumpPosition({value[0],value[1],value[2]},relative,p);}catch(...){p.failed=true;throw;}
}
void ActorResourcePose::ResetTransform(){
    auto& p=*impl_;p.Validate();Need(p.initialized,"actor resource pose not initialized");Impl::Guard guard(p.busy);
    try{(void)p.resource.ResetClumpTransform(p);}catch(...){p.failed=true;throw;}
}
bool ActorResourcePose::Failed()const{return impl_->failed;}
ActorSecondaryRootServices MakeActorSecondaryRootServices(std::shared_ptr<ActorRenderer> secondary){
    Need(bool(secondary),"secondary root services require actual resource");
    auto root=secondary->OriginalRootConsumer();
    return {
        [secondary,root](const ActorMatrixState& matrix){
            ActorRootEvent event{ActorRootOperation::transform};event.combine=ActorRootCombine::replace;event.transform=matrix;
            (void)root(event);Need(secondary->BorrowRootFrameState().modelling==matrix,"secondary transform did not update actual root/flags");
        },
        [secondary,root]{(void)secondary;(void)root({ActorRootOperation::update_objects});}
    };
}
}
