#include "shadow_camera_services.h"
#if defined(RW_GL3)
#include "shadow_camera.h"
#else
#include <rw.h>
#endif
#include "core/scene/camera_resource_helpers.h"
#include "core/scene/camera_render_pass.h"
#include "core/compat/rw_math_compat.h"
#include "actor_state_codec.h"
#include "camera_runtime_state.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>
namespace pal4::graphics {
namespace {
[[noreturn]] void Invalid(){throw std::invalid_argument("shadow camera: foreign field or unsupported lifecycle operation");}
class Camera final:public portable::ShadowCamera,private ICameraRenderGeometryRuntime,private ICameraResourceRuntime {
    // Native camera/frame must retire before the engine lease.
    LibrwShadowCameraServices services_;
    rw::Camera* camera_{};
    rw::Frame* frame_{};
    rw::Camera* auxiliary_{};
    rw::Frame* auxiliaryFrame_{};
    rw::Matrix sourceLocal_{},sourceWorld_{};
    portable::ShadowCameraInput input_;
    CameraRenderState state_;
    bool initialized_{};
public:
    std::array<rw::Frame*,2> FramesFor(const portable::RenderDevice& device)const{
        actor_state::Require(&device==&services_.device,"global Frame checkpoint: foreign shadow camera device");
        (void)CaptureRuntimeState();return {frame_,auxiliaryFrame_};
    }
private:
    static constexpr std::uint32_t cameraId=0x1000,frameId=0x2000,sourceId=0x3000,
        sourceFrameId=0x4000,dimensionsId=0x5000,targetId=0x6000,ltmId=0x7000,sourceLtmId=0x8000;
    void Current()const{if(!services_.current())throw std::logic_error("shadow camera requires its current engine context");}
    static rw::Matrix Matrix(const std::array<float,16>& in,std::uint32_t flags){
        for(float v:in)if(!std::isfinite(v))throw std::invalid_argument("shadow camera source is not finite");
        if(in[3]!=0 || in[7]!=0 || in[11]!=0 || in[15]!=1)throw std::invalid_argument("shadow camera source is not affine");
        rw::Matrix out{};out.right={in[0],in[1],in[2]};out.up={in[4],in[5],in[6]};
        out.at={in[8],in[9],in[10]};out.pos={in[12],in[13],in[14]};out.flags=flags;return out;
    }
    static std::array<rw::Matrix,2> Sources(const portable::ShadowCameraInput& in){
        auto local=Matrix(in.sourceLocal,in.localFlags),world=Matrix(in.sourceWorld,in.worldFlags);
        for(float v:in.dimensions)if(!std::isfinite(v))throw std::invalid_argument("shadow camera dimensions are not finite");
        for(float v:in.target)if(!std::isfinite(v))throw std::invalid_argument("shadow camera target is not finite");
        if(in.dimensions[3]<=0 || in.target[3]<0)throw std::invalid_argument("shadow camera radius is invalid");
        return {local,world};
    }
    void Input(const portable::ShadowCameraInput& in){
        const auto matrices=Sources(in);sourceLocal_=matrices[0];sourceWorld_=matrices[1];input_=in;
    }
    static std::array<std::uint32_t,42> InputWords(const portable::ShadowCameraInput& input){
        std::array<std::uint32_t,42> words{};unsigned at{};
        const auto copy=[&](const auto& values){for(float value:values)words[at++]=std::bit_cast<std::uint32_t>(value);};
        copy(input.sourceLocal);copy(input.sourceWorld);copy(input.dimensions);copy(input.target);
        words[40]=input.localFlags;words[41]=input.worldFlags;return words;
    }
    static portable::ShadowCameraInput ReadInput(const std::array<std::uint32_t,42>& words){
        portable::ShadowCameraInput input;unsigned at{};
        const auto copy=[&](auto& values){for(float& value:values)value=actor_state::Float(words[at++]);};
        copy(input.sourceLocal);copy(input.sourceWorld);copy(input.dimensions);copy(input.target);
        input.localFlags=words[40];input.worldFlags=words[41];return input;
    }
    void Idle()const{
        Current();actor_state::Require(services_.device.resourceChangesAllowed(),"shadow camera checkpoint requires an idle device");
    }
    portable::RenderCamera Pose(){
        const auto& m=*frame_->getLTM();portable::RenderCamera result;
        result.eye={m.pos.x,m.pos.y,m.pos.z};result.right={m.right.x,m.right.y,m.right.z};
        result.up={m.up.x,m.up.y,m.up.z};result.at={m.at.x,m.at.y,m.at.z};
        result.nearPlane=camera_->nearPlane;result.farPlane=camera_->farPlane;
        result.viewWindow={camera_->viewWindow.x,camera_->viewWindow.y};result.projection=portable::RenderProjection::parallel;return result;
    }
    class Sequence final:public ICameraRenderPassRuntime {
        Camera& owner_;portable::ShadowMaskStages& stages_;bool downsample_;
        [[noreturn]] static void Unsupported(){throw std::logic_error("mask sequence has no world projection/fog service");}
    public:
        static constexpr std::uint32_t clump=0x9000,primary=0xa000,stereo=0xb000,effects=0xc000,auxiliary=0xd000;
        Sequence(Camera& owner,portable::ShadowMaskStages& stages,bool downsample):owner_(owner),stages_(stages),downsample_(downsample){}
        void SetProjection(std::uint32_t,std::uint32_t,std::uint32_t,float,float)override{Unsupported();}
        void TraverseSectors(std::uint32_t,std::uint32_t,CameraRenderState&)override{Unsupported();}
        void TraceNoop()override{Unsupported();}
        void RenderCollision(std::uint32_t,std::uint32_t,std::uint32_t,const float*,float,float,std::uint32_t)override{Unsupported();}
        void UpdateTarget(std::uint32_t camera,std::uint32_t target)override{
            if(camera!=cameraId || target!=targetId)Invalid();
            (void)CameraResourceHelpers::UpdateTarget(camera,target,owner_);
        }
        void ForAllAtomics(std::uint32_t object,std::uint32_t callback)override{
            if(object!=clump || (callback!=CameraRenderPass::kPreClumpCallback && callback!=CameraRenderPass::kPostClumpCallback))Invalid();
            stages_.PrepareGeometry(callback==CameraRenderPass::kPostClumpCallback);
        }
        void RenderSceneInternal(std::uint32_t camera,std::uint32_t object,bool normal,std::uint32_t callback,std::uint32_t argument)override{
            if(camera!=cameraId || object!=clump || !normal || callback || argument)Invalid();
            stages_.RenderMask(owner_.Pose());
        }
        void RenderStereo(std::uint32_t to,std::uint32_t from,std::uint32_t camera)override{
            if(to!=stereo || from!=primary || camera!=auxiliary || !downsample_)Invalid();
            stages_.Downsample();
        }
        void RenderEffects(std::uint32_t raster,std::uint32_t other,std::uint32_t camera,std::uint32_t iterations)override{
            if(raster!=(downsample_?stereo:primary) || other!=effects || camera!=auxiliary)Invalid();
            stages_.Filter(iterations);
        }
        float ReadFloat(std::uint32_t)override{Unsupported();}
        std::uint32_t RenderFog(std::uint32_t,std::uint32_t,float,float,float,std::uint32_t)override{Unsupported();}
    };
    class Projection final:public ICameraRenderPassRuntime {
        Camera& owner_;const CameraRenderState& state_;portable::RenderTexture& mask_;
        const portable::ShadowProjectionQuery& query_;
        [[noreturn]] static void Unsupported(){throw std::logic_error("ordinary shadow projection reached a non-ground stage");}
    public:
        static constexpr std::uint32_t world=0xe000,mask=0xf000;
        portable::ShadowProjectionStats stats;
        Projection(Camera& owner,const CameraRenderState& state,portable::RenderTexture& image,const portable::ShadowProjectionQuery& query)
            :owner_(owner),state_(state),mask_(image),query_(query){}
        void RenderCollision(std::uint32_t camera,std::uint32_t raster,std::uint32_t scene,const float* bounds,float strength,float,std::uint32_t mode)override{
            if(camera!=cameraId||raster!=mask||scene!=world||bounds!=state_.maximum)Invalid();
            // RenderWorld reads the shadow Frame modelling matrix (+16), not
            // the main camera or a reconstructed pose with guessed flags.
            const auto& m=owner_.frame_->matrix;portable::ShadowProjectionInput input;
            input.camera_world={m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,
                m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1};
            input.matrix_flags=m.flags;input.view_window=owner_.camera_->viewWindow.x;
            input.intensity=strength;input.mode=mode;
            std::copy_n(state_.maximum,3,input.box.maximum.begin());std::copy_n(state_.minimum,3,input.box.minimum.begin());
            std::string error;
            if(!owner_.services_.device.renderShadowProjection(mask_,input,query_,stats,error))throw std::runtime_error(error);
        }
        void SetProjection(std::uint32_t,std::uint32_t,std::uint32_t,float,float)override{Unsupported();}
        void TraverseSectors(std::uint32_t,std::uint32_t,CameraRenderState&)override{Unsupported();}
        void TraceNoop()override{Unsupported();}
        void UpdateTarget(std::uint32_t,std::uint32_t)override{Unsupported();}
        void ForAllAtomics(std::uint32_t,std::uint32_t)override{Unsupported();}
        void RenderSceneInternal(std::uint32_t,std::uint32_t,bool,std::uint32_t,std::uint32_t)override{Unsupported();}
        void RenderStereo(std::uint32_t,std::uint32_t,std::uint32_t)override{Unsupported();}
        void RenderEffects(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{Unsupported();}
        float ReadFloat(std::uint32_t)override{Unsupported();}
        std::uint32_t RenderFog(std::uint32_t,std::uint32_t,float,float,float,std::uint32_t)override{Unsupported();}
    };
    rw::Matrix& At(std::uint32_t address){
        if(address==frameId+16)return frame_->matrix;
        if(address==sourceFrameId+16)return sourceLocal_;
        if(address==ltmId)return frame_->ltm;
        if(address==sourceLtmId)return sourceWorld_;
        Invalid();
    }
    std::uint32_t ReadWord(std::uint32_t p)override{
        if(p==cameraId+4)return frameId;
        if(p==sourceId+4)return sourceFrameId;
        Invalid();
    }
    float ReadFloat(std::uint32_t p)override{
        if(p%4)Invalid();
        if(p>=dimensionsId && p<dimensionsId+16)return input_.dimensions[(p-dimensionsId)/4];
        if(p>=targetId && p<targetId+16)return input_.target[(p-targetId)/4];
        if(p==cameraId+132)return camera_->farPlane;
        for(auto base:{frameId+16,sourceFrameId+16,ltmId,sourceLtmId})if(p>=base && p<base+64){
            float value;const auto& m=At(base);std::memcpy(&value,reinterpret_cast<const char*>(&m)+(p-base),4);return value;
        }
        Invalid();
    }
    void WriteFloat(std::uint32_t p,float value)override{
        if(p<ltmId || p>=ltmId+64 || p%4)Invalid();
        std::memcpy(reinterpret_cast<char*>(&frame_->ltm)+(p-ltmId),&value,4);
    }
    void CopyMatrix(std::uint32_t to,std::uint32_t from)override{At(to)=At(from);}
    void UpdateFrame(std::uint32_t frame)override{if(frame!=frameId)Invalid();frame_->updateObjects();}
    std::uint32_t GetTransform(std::uint32_t frame)override{
        if(frame==sourceFrameId)return sourceLtmId;
        if(frame!=frameId)Invalid();
        (void)frame_->getLTM();return ltmId;
    }
    void Normalize(CameraRenderVector3& v)override{
        portable::rw_math::Vector3 out;const portable::rw_math::Vector3 in{v.x,v.y,v.z};
        (void)portable::rw_math::Normalize(out,in);v={out[0],out[1],out[2]};
    }
    void ApplyTransform(std::uint32_t frame,std::uint32_t matrix,std::uint32_t mode)override{
        if(frame!=frameId || mode!=0)Invalid();
        frame_->transform(&At(matrix),rw::COMBINEREPLACE);
    }
    std::uint32_t SetClip(std::uint32_t camera,float value)override{return CameraResourceHelpers::SetClipAndWindow(camera,value,*this);}
    void SetFarClip(std::uint32_t camera,float v)override{if(camera!=cameraId)Invalid();camera_->setFarPlane(v);}
    void SetNearClip(std::uint32_t camera,float v)override{if(camera!=cameraId)Invalid();camera_->setNearPlane(v);}
    void SetViewWindow(std::uint32_t camera,float x,float y)override{if(camera!=cameraId)Invalid();const rw::V2d window{x,y};camera_->setViewWindow(&window);}
    void TranslateFrame(std::uint32_t frame,const CameraRenderVector3& offset,std::uint32_t mode)override{
        if(frame!=frameId || mode!=2)Invalid();
        const rw::V3d v{offset.x,offset.y,offset.z};frame_->translate(&v,rw::COMBINEPOSTCONCAT);
    }
    void WriteWord(std::uint32_t,std::uint32_t)override{Invalid();}
    std::uint32_t CreateCamera()override{Invalid();}
    std::uint32_t CreateFrame()override{Invalid();}
    void AttachFrame(std::uint32_t,std::uint32_t)override{Invalid();}
    std::uint32_t CreateRaster(std::uint32_t,std::uint32_t,std::uint32_t,std::uint32_t)override{Invalid();}
    void SetProjection(std::uint32_t,std::uint32_t)override{Invalid();}
    void DestroyFrame(std::uint32_t)override{Invalid();}
    void DestroyRaster(std::uint32_t)override{Invalid();}
    std::uint32_t DestroyCamera(std::uint32_t)override{Invalid();}
public:
    explicit Camera(LibrwShadowCameraServices services):services_(std::move(services)){
        if(!services_.current || !services_.frameActive || !services_.processTexture)
            throw std::invalid_argument("shadow camera requires live graphics services");
        Current();camera_=rw::Camera::create();if(!camera_)throw std::runtime_error("shadow camera allocation failed");
        frame_=rw::Frame::create();if(!frame_){camera_->destroy();throw std::runtime_error("shadow camera frame allocation failed");}
        camera_->setFrame(frame_);camera_->setProjection(rw::Camera::PARALLEL);
        auxiliary_=rw::Camera::create();auxiliaryFrame_=rw::Frame::create();
        if(!auxiliary_||!auxiliaryFrame_){
            if(auxiliary_)auxiliary_->destroy();
            if(auxiliaryFrame_)auxiliaryFrame_->destroy();
            camera_->setFrame(nullptr);frame_->destroy();camera_->destroy();throw std::runtime_error("shadow auxiliary camera allocation failed");
        }
        // Original CameraRenderObject::Initialize creates this camera through
        // CameraResourceHelpers::Create, without the primary SetClip call.
        // Keep the library defaults (near .05, far 10, window 1) intact.
        auxiliary_->setFrame(auxiliaryFrame_);auxiliary_->setProjection(rw::Camera::PARALLEL);
        state_.camera=cameraId;state_.source_frame=sourceId;state_.dimensions=dimensionsId;state_.target=targetId;
    }
    ~Camera()override{
        auxiliary_->setFrame(nullptr);auxiliaryFrame_->destroy();auxiliary_->destroy();
        camera_->setFrame(nullptr);frame_->destroy();camera_->destroy();
    }
    portable::ShadowCameraRuntimeState CaptureRuntimeState()const override{
        Idle();portable::ShadowCameraRuntimeState out;
        out.primary=camera_state::CaptureNumeric(*camera_);out.auxiliary=camera_state::CaptureNumeric(*auxiliary_);
        out.source_local=actor_state::Capture(sourceLocal_);out.source_world=actor_state::Capture(sourceWorld_);
        out.input=InputWords(input_);out.initialized=initialized_;out.frustum_type=state_.frustum_type;
        for(unsigned i=0;i<3;++i){out.bounds[i]=std::bit_cast<std::uint32_t>(state_.maximum[i]);out.bounds[3+i]=std::bit_cast<std::uint32_t>(state_.minimum[i]);}
        const std::array<rw::Frame*,2> roots{frame_,auxiliaryFrame_};
        FORLIST(link,rw::engine->frameDirtyList)for(unsigned i=0;i<roots.size();++i)if(link==&roots[i]->inDirtyList)out.dirty_order.push_back(i);
        return out;
    }
    void RestoreRuntimeState(const portable::ShadowCameraRuntimeState& saved)override{
        Idle();using actor_state::Require;
        Require(saved.version==1,"shadow camera checkpoint version differs");
        camera_state::ValidateNumeric(saved.primary);camera_state::ValidateNumeric(saved.auxiliary);
        Require(saved.primary.projection==rw::Camera::PARALLEL&&saved.auxiliary.projection==rw::Camera::PARALLEL,"shadow camera checkpoint projection differs");
        const auto input=ReadInput(saved.input);
        const auto local=actor_state::Restore(saved.source_local),world=actor_state::Restore(saved.source_world);
        if(saved.initialized){
            const auto matrices=Sources(input);
            Require(actor_state::Capture(matrices[0])==saved.source_local&&actor_state::Capture(matrices[1])==saved.source_world,"shadow camera checkpoint source/input mismatch");
        }else{
            const rw::Matrix empty{};
            Require(saved.input==InputWords(portable::ShadowCameraInput{})&&saved.source_local==actor_state::Capture(empty)&&saved.source_world==actor_state::Capture(empty),"shadow camera checkpoint has uninitialized source data");
        }
        Require(saved.frustum_type==0||saved.frustum_type==4,"shadow camera checkpoint frustum type differs");
        for(auto word:saved.bounds)(void)actor_state::Float(word);
        std::array<bool,2> dirty{};
        for(auto index:saved.dirty_order){Require(index<dirty.size()&&!dirty[index],"shadow camera checkpoint invalid dirty order");dirty[index]=true;}
        const std::array<const portable::RenderCameraNumericState*,2> states{&saved.primary,&saved.auxiliary};
        for(unsigned i=0;i<states.size();++i)Require(dirty[i]==bool(states[i]->frame.private_flags&rw::Frame::HIERARCHYSYNC),"shadow camera checkpoint dirty flags/order mismatch");
        // All validation precedes publication. No getter, synchronization,
        // camera/game setter, draw or allocation runs while applying state.
        const std::array<rw::Frame*,2> roots{frame_,auxiliaryFrame_};
        for(auto* root:roots)if(root->object.privateFlags&rw::Frame::HIERARCHYSYNC)root->inDirtyList.remove();
        camera_state::ApplyNumeric(*camera_,saved.primary);camera_state::ApplyNumeric(*auxiliary_,saved.auxiliary);
        sourceLocal_=local;sourceWorld_=world;input_=input;initialized_=saved.initialized;state_.frustum_type=saved.frustum_type;
        for(unsigned i=0;i<3;++i){state_.maximum[i]=std::bit_cast<float>(saved.bounds[i]);state_.minimum[i]=std::bit_cast<float>(saved.bounds[3+i]);}
        for(auto index:saved.dirty_order)rw::engine->frameDirtyList.append(&roots[index]->inDirtyList);
    }
    void Downsample(portable::RenderTexture& to,portable::RenderTexture& from)override{
        Current();std::string error;if(!services_.processTexture(*auxiliary_,to,from,false,0,error))throw std::runtime_error(error);
    }
    void Filter(portable::RenderTexture& first,portable::RenderTexture& effects,std::uint32_t iterations)override{
        Current();std::string error;if(!services_.processTexture(*auxiliary_,first,effects,true,iterations,error))throw std::runtime_error(error);
    }
    void Initialize(const portable::ShadowCameraInput& in)override{
        Current();Input(in);
        (void)CameraResourceHelpers::CopyFrame(cameraId,sourceId,*this);
        (void)CameraResourceHelpers::SetClipAndWindow(cameraId,input_.dimensions[3]*2.0f,*this);
        (void)CameraResourceHelpers::UpdateTarget(cameraId,targetId,*this);initialized_=true;
    }
    portable::ShadowCameraSnapshot Update(const portable::ShadowCameraInput& in,bool move,bool special,float scale)override{
        Current();if(!initialized_)throw std::logic_error("shadow camera update before initialization");
        if(!std::isfinite(scale))throw std::invalid_argument("shadow frustum scale is not finite");
        Input(in);
        (void)CameraRenderGeometry::UpdatePosition(state_,move,*this);
        (void)CameraResourceHelpers::UpdateTarget(cameraId,targetId,*this);
        (void)CameraRenderGeometry::UpdateFrustum(state_,special,scale,*this);
        portable::ShadowCameraSnapshot result;result.camera=Pose();
        std::copy_n(state_.maximum,3,result.maximum.begin());std::copy_n(state_.minimum,3,result.minimum.begin());result.frustumType=state_.frustum_type;return result;
    }
    portable::RenderCamera RenderSequence(const portable::ShadowCameraInput& in,const portable::ShadowMaskSequenceOptions& options,portable::ShadowMaskStages& stages)override{
        Current();if(!initialized_)throw std::logic_error("shadow mask sequence before initialization");Input(in);
        // Call-local role tags map to actual resources in stages, never native
        // pointers or dummy camera/raster allocations. This owner supplies its
        // independent auxiliary camera for the serialized texture stages.
        auto state=state_;state.active=1;state.clump=Sequence::clump;state.primary_raster=Sequence::primary;
        state.stereo_raster=Sequence::stereo;state.effects_raster=Sequence::effects;state.auxiliary_camera=Sequence::auxiliary;
        CameraRenderGlobals globals;globals.stereo=options.downsample;globals.post_process_mode=options.filterPasses;
        Sequence sequence(*this,stages,options.downsample);
        (void)CameraRenderPass::RenderScene(state,0,0,0,options.moveAlongTarget,globals,*this,sequence);
        return Pose();
    }
    portable::ShadowProjectionStats ProjectGround(portable::RenderTexture& mask,const portable::ShadowGroundSettings& settings,const portable::ShadowProjectionQuery& query,const std::array<float,4>* currentTarget)override{
        Current();if(!initialized_||!services_.frameActive())throw std::logic_error("shadow ground projection requires an initialized shadow camera and active main frame");
        if(!std::isfinite(settings.strength)||!std::isfinite(settings.frustumScale))throw std::invalid_argument("shadow ground settings are not finite");
        if(currentTarget){
            for(float value:*currentTarget)if(!std::isfinite(value))throw std::invalid_argument("shadow current target is not finite");
            if((*currentTarget)[3]<0)throw std::invalid_argument("shadow current target radius is invalid");
            // Render reads the current borrowed target only for UpdateFrustum;
            // do not reorient the camera or regenerate the earlier mask here.
            input_.target=*currentTarget;
        }
        auto state=state_;state.active=1;state.world=Projection::world;state.current_raster=Projection::mask;
        CameraRenderGlobals globals;globals.render_enabled=settings.enabled;globals.fog_strength=settings.strength;
        globals.frustum_scale=settings.frustumScale;globals.fog_option=settings.mode;
        Projection projection(*this,state,mask,query);
        CameraRenderPass::Render(state,0,globals,*this,projection);
        return projection.stats;
    }
};
}
std::unique_ptr<portable::ShadowCamera> CreateLibrwShadowCameraWithServices(LibrwShadowCameraServices services){
    return std::make_unique<Camera>(std::move(services));
}
#if defined(RW_GL3)
std::unique_ptr<portable::ShadowCamera> CreateLibrwShadowCamera(std::shared_ptr<LibrwDevice> device){
    if(!device)throw std::invalid_argument("shadow camera requires a librw device");
    auto* owner=device.get();
    return CreateLibrwShadowCameraWithServices({*owner,std::move(device),
        [owner]{return owner->contextCurrent();},
        [owner]{return owner->frameActive();},
        [owner](rw::Camera& camera,portable::RenderTexture& to,portable::RenderTexture& from,
                bool repeated,std::uint32_t iterations,std::string& error){
            return owner->processShadowTexture(camera,to,from,repeated,iterations,error);
        }});
}
std::array<rw::Frame*,2> LibrwShadowCameraFrames(const portable::ShadowCamera& camera,const std::shared_ptr<LibrwDevice>& device){
    const auto* owned=dynamic_cast<const Camera*>(&camera);actor_state::Require(owned!=nullptr&&device!=nullptr,"global Frame checkpoint: foreign shadow camera backend");return owned->FramesFor(*device);
}
#endif
}
