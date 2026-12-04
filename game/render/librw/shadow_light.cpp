#include "shadow_light.h"
#include "rw.h"
#include "actor_state_codec.h"
#include "core/resources/game_resource_manager.h"
#include <cmath>
namespace pal4::graphics {
ActorRoot::ActorRoot():frame(rw::Frame::create()){
    if(!frame)throw std::runtime_error("actor root allocation failed");
}
ActorRoot::~ActorRoot(){frame->destroy();}
namespace {
[[noreturn]] void Invalid(){throw std::invalid_argument("shadow light identity or ownership mismatch");}
class Light final:public portable::ShadowLight,private GameResourceManagerRuntimeStub {
    std::shared_ptr<ActorRoot> root_;
    rw::Light* light_{};
    rw::Frame* frame_{};
    static constexpr std::uint32_t clumpId=0x1000,lightId=0x2000,frameId=0x3000,rootId=0x4000;
    void Retire()noexcept{
        if(light_)light_->setFrame(nullptr);
        if(frame_)frame_->destroy();
        if(light_)light_->destroy();
        frame_=nullptr;light_=nullptr;
        root_->lightOwned=false;
    }
    std::uint32_t CreateLight(std::uint32_t type)override{
        if(type!=1 || light_)Invalid();
        light_=rw::Light::create(rw::Light::DIRECTIONAL);return light_?lightId:0;
    }
    std::uint32_t CreateFrame()override{
        if(frame_)Invalid();
        frame_=rw::Frame::create();return frame_?frameId:0;
    }
    void FrameRotate(std::uint32_t frame,std::uint32_t axis,float degrees,std::uint32_t combine)override{
        if(frame!=frameId || !frame_ || axis<0x8c6ff0u || axis>0x8c7008u || (axis-0x8c6ff0u)%12 || combine>2)Invalid();
        constexpr rw::V3d axes[]{{1,0,0},{0,1,0},{0,0,1}};
        frame_->rotate(&axes[(axis-0x8c6ff0u)/12],degrees,static_cast<rw::CombineOp>(combine));
    }
    void SetLightFrame(std::uint32_t light,std::uint32_t frame)override{
        if(light!=lightId || !light_ || frame!=frameId || !frame_)Invalid();
        light_->setFrame(frame_);
    }
    std::uint32_t LightFrame(std::uint32_t light)override{
        if(light!=lightId || !light_ || light_->getFrame()!=frame_)Invalid();
        return frameId;
    }
    std::uint32_t ClumpFrame(std::uint32_t clump)override{
        if(clump!=clumpId || !root_->active)Invalid();
        return rootId;
    }
    void AddFrameChild(std::uint32_t parent,std::uint32_t child)override{
        if(parent!=rootId || child!=frameId || !root_->active || !frame_)Invalid();
        root_->frame->addChild(frame_);
    }
    void DestroyLight(std::uint32_t light)override{
        if(light!=lightId || !light_ || frame_)Invalid();
        light_->destroy();light_=nullptr;
    }
    static std::array<float,16> Matrix(const rw::Matrix& m){
        return {m.right.x,m.right.y,m.right.z,0,m.up.x,m.up.y,m.up.z,0,
            m.at.x,m.at.y,m.at.z,0,m.pos.x,m.pos.y,m.pos.z,1};
    }
public:
    rw::Frame* FrameFor(const std::shared_ptr<ActorRoot>& root)const{
        actor_state::Require(root==root_,"shadow light checkpoint: foreign actor light");
        (void)CaptureRuntimeState();return frame_;
    }
    explicit Light(std::shared_ptr<ActorRoot> root):root_(std::move(root)){
        if(!root_ || !root_->active || root_->lightOwned)Invalid();
        GameResourceManager resource;resource.words[12]=clumpId;
        try{if(!resource.InitializeShadowLight(*this))throw std::runtime_error("original shadow light initialization failed");}
        catch(...){Retire();throw;}
        root_->lightOwned=true;
    }
    ~Light()override{Retire();}
    portable::ShadowLightRuntimeState CaptureRuntimeState()const override{
        using actor_state::Require;
        Require(root_->active&&root_->lightOwned&&light_&&frame_,"shadow light checkpoint: retired owner");
        Require(light_->getFrame()==frame_&&frame_->getParent()==root_->frame&&frame_->root==root_->frame,
            "shadow light checkpoint: foreign frame ownership");
        Require(light_->getType()==rw::Light::DIRECTIONAL&&!light_->world&&!light_->clump,
            "shadow light checkpoint: unsupported light binding");
        portable::ShadowLightRuntimeState out;
        out.parent=actor_state::Capture(*root_->frame);out.frame=actor_state::Capture(*frame_);
        const std::array values{light_->radius,light_->color.red,light_->color.green,light_->color.blue,light_->color.alpha,light_->minusCosAngle};
        for(unsigned i=0;i<values.size();++i){Require(std::isfinite(values[i]),"shadow light checkpoint: nonfinite light");out.values[i]=std::bit_cast<std::uint32_t>(values[i]);}
        out.flags=light_->object.object.flags;out.private_flags=light_->object.object.privateFlags;
        return out;
    }
    void RestoreRuntimeState(const portable::ShadowLightRuntimeState& saved)override{
        using actor_state::Require;
        const auto current=CaptureRuntimeState();
        Require(saved.version==1,"shadow light checkpoint: version differs");
        actor_state::Validate(saved.parent,true);actor_state::Validate(saved.frame,false);
        Require(saved.parent==current.parent,"shadow light checkpoint: parent not restored");
        Require(saved.flags<=255&&saved.private_flags<=255,"shadow light checkpoint: flags overflow");
        std::array<float,6> values;for(unsigned i=0;i<values.size();++i)values[i]=actor_state::Float(saved.values[i]);
        // No setters/synchronization: retain the new object's callbacks, parent,
        // links and library ownership. All validation precedes publication.
        actor_state::Restore(*frame_,saved.frame);
        light_->radius=values[0];light_->color={values[1],values[2],values[3],values[4]};light_->minusCosAngle=values[5];
        light_->object.object.flags=saved.flags;light_->object.object.privateFlags=saved.private_flags;
    }
    portable::ShadowCameraInput CameraInput(const std::array<float,4>& dimensions,const std::array<float,4>& target)override{
        if(!root_->active)throw std::logic_error("shadow light renderer has retired");
        for(float v:dimensions)if(!std::isfinite(v))throw std::invalid_argument("nonfinite shadow dimensions");
        for(float v:target)if(!std::isfinite(v))throw std::invalid_argument("nonfinite shadow target");
        const auto& local=frame_->matrix;const auto& world=*frame_->getLTM();
        portable::ShadowCameraInput result;result.sourceLocal=Matrix(local);result.sourceWorld=Matrix(world);
        result.localFlags=local.flags;result.worldFlags=world.flags;result.dimensions=dimensions;result.target=target;return result;
    }
};
}
std::unique_ptr<portable::ShadowLight> CreateLibrwShadowLight(std::shared_ptr<ActorRoot> root){return std::make_unique<Light>(std::move(root));}
rw::Frame* LibrwShadowLightFrame(const portable::ShadowLight& light,const std::shared_ptr<ActorRoot>& root){
    const auto* native=dynamic_cast<const Light*>(&light);
    actor_state::Require(native!=nullptr,"shadow light checkpoint: foreign light backend");return native->FrameFor(root);
}
}
