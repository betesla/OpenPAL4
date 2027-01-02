#include "core/objects/game_camera.h"
#include "core/session/quality_policy.h"
#include "core/scene/camera_matrix.h"
#include "core/scene/camera_distance_presets.h"
#include "core/scene/camera_system_initializer.h"
#include "core/scene/camera_mode_configuration.h"
#include "core/scene/camera_controller_access.h"
#include "core/scene/camera_bounds.h"
#include "core/scene/camera_parameter_setters.h"
#include "core/scene/camera_environment_probe.h"
#include "core/scene/camera_obstacle_check.h"
#include "core/compat/rw_world_line.h"
#include "rwbase.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace pal4::portable {
namespace {
using Vector=std::array<float,3>;
float Read(const pal4::CameraDataState& s,std::size_t o){return std::bit_cast<float>(s.At(o));}
void Write(pal4::CameraDataState& s,std::size_t o,float value){s.At(o)=std::bit_cast<std::uint32_t>(value);}
Vector ReadVector(const pal4::CameraDataState& s,std::size_t o){return {Read(s,o),Read(s,o+4),Read(s,o+8)};}
float Dot(Vector a,Vector b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vector ToVector(const rw::V3d& value){return {value.x,value.y,value.z};}
rw::V3d ToRwVector(const Vector& value){return rw::makeV3d(value[0],value[1],value[2]);}
void Finite(Vector p){for(float f:p)if(!std::isfinite(f))throw std::invalid_argument("non-finite game camera vector");}
class Camera final:public pal4::ICameraDataRuntime,public pal4::ICameraMatrixRuntime,
    public pal4::ICameraBoundsRuntime,public pal4::ICameraParameterRuntime,
    public pal4::ICameraAnimationRuntime,public pal4::ICameraEnvironmentRuntime,public pal4::ICameraObstacleRuntime {
public:
    pal4::CameraDataState state;
    GameCameraConfig config;
    std::function<std::int32_t()> random;
    GameCameraSystem::ObstacleProbe obstacle_probe;
    const Scene* world{};
    rw::Matrix inverseBoundsFrame{};
    Vector boundsHalfExtent{},boundsTransformedCenter{};
    std::uint32_t anchor{1};
    pal4::CameraBounds bounds{*this};pal4::CameraMatrix matrix{*this,bounds};
    pal4::CameraParameterSetters parameters{*this};
    pal4::CameraEnvironmentProbe environment{*this};pal4::CameraObstacleCheck obstacle{*this};
    pal4::CameraAnimation animation{*this,environment,obstacle};
    explicit Camera(GameCameraConfig value):config(value) {
        pal4::CameraData data(*this);data.Construct(state);state.At(0)=1;
        // CameraSystemInitializer: target 0, distance 350, pitch 30, yaw 225.
        Set({0,0,0},{225,30,0},350);
    }
    void Set(Vector target,Vector angles,float distance) {
        anchor=1;
        Finite(target);Finite(angles);if(!std::isfinite(distance))throw std::invalid_argument("non-finite camera distance");
        for(unsigned i=0;i<3;++i)Write(state,0x74+i*4,target[i]);
        (void)parameters.SetAnglesAndDistance(state,angles,distance,1);
    }
    float MinimumDistance() override{return config.near_clip;}
    float MaximumDistance() override{return config.far_clip;}
    std::uint32_t UpdateMatrix(pal4::CameraDataState& data,std::uint32_t mode) override{return matrix.Update(data,mode).value_or(0);}
    void InitializeNested(pal4::CameraDataState&,std::uint32_t) override{}
    void DestroyNested(pal4::CameraDataState&,std::uint32_t) override{}
    void DestroyCamera(pal4::CameraDataState&) override{}
    std::uint32_t NullFunctionSentinel() override{return 0;}
    void Rotate(pal4::CameraDataState& data,std::uint32_t offset,const Vector& axis,float degrees,std::uint32_t mode) override {
        if(mode!=0 && mode!=2)throw std::runtime_error("unsupported game camera matrix combine");
        rw::Matrix matrix{};
        matrix.right=rw::makeV3d(Read(data,offset),Read(data,offset+4),Read(data,offset+8));
        matrix.flags=data.At(offset+12);
        matrix.up=rw::makeV3d(Read(data,offset+16),Read(data,offset+20),Read(data,offset+24));
        matrix.at=rw::makeV3d(Read(data,offset+32),Read(data,offset+36),Read(data,offset+40));
        matrix.pos=rw::makeV3d(Read(data,offset+48),Read(data,offset+52),Read(data,offset+56));
        const auto library_axis=rw::makeV3d(axis[0],axis[1],axis[2]);
        matrix.rotate(&library_axis,degrees,mode==0?rw::COMBINEREPLACE:rw::COMBINEPOSTCONCAT);
        const auto write_vector=[&](std::uint32_t base,const rw::V3d& value){
            Write(data,base,value.x);Write(data,base+4,value.y);Write(data,base+8,value.z);
        };
        write_vector(offset,matrix.right);write_vector(offset+16,matrix.up);
        write_vector(offset+32,matrix.at);write_vector(offset+48,matrix.pos);
        data.At(offset+12)=matrix.flags;
    }
    std::uint32_t CameraFrame(std::uint32_t) override{return 1;}
    void SetFrameIdentity(std::uint32_t) override{}
    void ApplyTransform(std::uint32_t,pal4::CameraDataState&,std::uint32_t,std::uint32_t) override{}
    void UpdateFrameObjects(std::uint32_t) override{}
    std::uint32_t CalculateBoundingBox(pal4::CameraDataState& data,std::uint32_t,
        const pal4::CameraBoundsVertices& vertices,const pal4::CameraBoundsMatrix&,std::uint32_t) override {
        // CameraBounds::Prepare supplies an identity matrix. Native
        // ClumpSpatialBounds composes it with the inverse camera frame.
        rw::Matrix frame{};
        frame.right=ToRwVector(ReadVector(data,0xa8u));
        frame.up=ToRwVector(ReadVector(data,0xb8u));
        frame.at=ToRwVector(ReadVector(data,0xc8u));
        frame.pos=ToRwVector(ReadVector(data,0xd8u));
        frame.flags=data.At(0xb4u);
        rw::Matrix::invert(&inverseBoundsFrame,&frame);
        std::array<rw::V3d,8> points{};
        for(std::size_t i=0;i<vertices.size();++i)points[i]=ToRwVector(vertices[i]);
        rw::V3d::transformPoints(points.data(),points.data(),static_cast<rw::int32>(points.size()),&inverseBoundsFrame);
        auto minimum=ToVector(points.front());
        auto maximum=minimum;
        for(const auto& point:points){
            const auto local=ToVector(point);
            for(std::size_t axis=0;axis<local.size();++axis){
                minimum[axis]=std::min(minimum[axis],local[axis]);
                maximum[axis]=std::max(maximum[axis],local[axis]);
            }
        }
        Vector center{};
        for(std::size_t axis=0;axis<center.size();++axis){
            center[axis]=(maximum[axis]+minimum[axis])*0.5f;
            boundsHalfExtent[axis]=(maximum[axis]-minimum[axis])*0.5f;
        }
        const auto localCenter=ToRwVector(center);
        rw::V3d transformedCenter{};
        rw::V3d::transformVectors(&transformedCenter,&localCenter,1,&inverseBoundsFrame);
        boundsTransformedCenter=ToVector(transformedCenter);
        return 0;
    }
    std::int32_t Random() override{if(!random)throw std::runtime_error("original camera shake RNG is not bound");return random();}
    std::uint32_t EnvironmentFrame(std::uint32_t) override{return world?1:0;}
    bool ProbeAuxiliary(std::uint32_t callback,const pal4::CameraSegment& segment,
                        float& limit,pal4::CameraPoint& point) override {
        if(callback!=0x5ec270u || !obstacle_probe)
            throw std::logic_error("unbound camera obstacle callback");
        return obstacle_probe(segment,limit,point);
    }
    bool Intersect(std::uint32_t,const pal4::CameraSegment& segment,pal4::CameraCollision& hit) override {
        const Vector start{segment[0],segment[1],segment[2]},end{segment[3],segment[4],segment[5]};
        const Vector direction{end[0]-start[0],end[1]-start[1],end[2]-start[2]};
        if(!world)return false;
        if(!world->bsp_source){if(world->vertices.empty())return false;throw std::logic_error("camera collision requires original BSP source");}
        bool found=false;hit.fraction=std::numeric_limits<float>::max();
        rw_collision::ForAllWorldLineIntersections(*world->bsp_source,start,end,[&](const auto& candidate){
            if(candidate.fraction<hit.fraction){hit.fraction=candidate.fraction;found=true;}return true;
        });
        if(found)for(unsigned i=0;i<3;++i)hit.point[i]=start[i]+hit.fraction*direction[i];
        return found;
    }
    float Magnitude(const Vector& v) override{return std::sqrt(Dot(v,v));}
    bool Intersects(pal4::CameraDataState& data,std::uint32_t,std::uint32_t point,std::uint32_t) override {
        const auto worldPoint=ToRwVector(ReadVector(data,point));
        rw::V3d localPoint{},transformedPoint{};
        rw::V3d::transformPoints(&localPoint,&worldPoint,1,&inverseBoundsFrame);
        rw::V3d::transformVectors(&transformedPoint,&localPoint,1,&inverseBoundsFrame);
        const auto value=ToVector(transformedPoint);
        const std::array<double,3> delta{
            static_cast<double>(value[0])-boundsTransformedCenter[0],
            static_cast<double>(value[1])-boundsTransformedCenter[1],
            static_cast<double>(value[2])-boundsTransformedCenter[2]};
        const std::array axes{inverseBoundsFrame.right,inverseBoundsFrame.up,inverseBoundsFrame.at};
        for(std::size_t axis=0;axis<axes.size();++axis){
            const auto& basis=axes[axis];
            const auto projected=static_cast<float>(basis.x*delta[0]+basis.y*delta[1]+basis.z*delta[2]);
            const double magnitude=std::abs(static_cast<double>(projected));
            const double extent=boundsHalfExtent[axis];
            // ClumpSpatialBounds::GetIntersectionDistance includes this
            // original tolerance on the projected boundary.
            if(magnitude>extent && magnitude-extent>=0.0049999999f)return false;
        }
        return true;
    }
};
}
struct GameCameraSystem::Impl final:pal4::ICameraSystemInitializerRuntime,
    pal4::ICameraModeConfigurationRuntime,pal4::ICameraControllerAccessRuntime,pal4::ICameraParameterRuntime {
    GameCameraConfig config;std::array<std::unique_ptr<Camera>,4> cameras;bool tracks_bound{};
    pal4::CameraControllerState controller;std::array<pal4::CameraSystemObjectState,4> objects;unsigned allocated{};
    static constexpr unsigned address=0x8000;
    static unsigned ObjectIndex(unsigned object){if(object<0x1000 || object>=0x1400 || (object-0x1000)%0x100)throw std::logic_error("invalid camera object handle");return (object-0x1000)/0x100;}
    static unsigned CameraIndex(unsigned camera){if(camera<0x2000 || camera>=0x2400 || (camera-0x2000)%0x100)throw std::logic_error("invalid camera data handle");return (camera-0x2000)/0x100;}
    void LogInitialization(bool) override{}
    pal4::CameraRenderRect RenderRect() override{return {0,0,800,600};}
    unsigned AllocateObject(unsigned bytes) override{if(bytes!=32 || allocated>=4)throw std::logic_error("invalid camera allocation");return 0x1000+allocated++*0x100;}
    void ConstructObject(unsigned object) override{objects.at(ObjectIndex(object))={};}
    bool SetupObject(unsigned object,const pal4::CameraSetupParameters& parameters) override{
        const auto i=ObjectIndex(object);objects[i].camera=0x2000+i*0x100;
        cameras[i]->Set(parameters.target,{parameters.angle_y,parameters.angle_x,parameters.angle_z},parameters.distance);return true;
    }
    pal4::CameraDataState& CameraDataForObject(unsigned object) override{return cameras.at(ObjectIndex(object))->state;}
    pal4::CameraSystemObjectState& ObjectAt(unsigned object) override{return objects.at(ObjectIndex(object));}
    pal4::CameraDataState& CameraDataAt(unsigned camera) override{return cameras.at(CameraIndex(camera))->state;}
    void ClearObjectCollection(unsigned object,unsigned offset) override{if(offset!=16)throw std::logic_error("invalid camera collection");ObjectAt(object).tasks={};}
    void SetFarClip(unsigned,float) override{throw std::logic_error("per-camera far clip is not bound");}
    std::optional<unsigned> FindNamedObject(const pal4::CameraControllerState&,unsigned,const char*) override{return {};}
    void ReportMissingCameraName(const char*) override{throw std::logic_error("camera name is not bound");}
    float MinimumDistance() override{return config.near_clip;}
    float MaximumDistance() override{return config.far_clip;}
    unsigned UpdateMatrix(pal4::CameraDataState& state,unsigned mode) override{
        for(auto& camera:cameras)if(&camera->state==&state){camera->anchor=mode;return camera->matrix.Update(state,mode).value_or(0);}
        throw std::logic_error("camera matrix owner is missing");
    }
};
GameCameraSystem::GameCameraSystem(GameCameraConfig config):impl_(std::make_unique<Impl>()) {
    if(!std::isfinite(config.near_clip) || !std::isfinite(config.far_clip) || !std::isfinite(config.view_scale) || config.near_clip<=0 || config.far_clip<=config.near_clip || config.view_scale<=0)
        throw std::invalid_argument("invalid game camera projection");
    impl_->config=config;for(auto& camera:impl_->cameras)camera=std::make_unique<Camera>(config);
    pal4::CameraSystemInitializer initializer(*impl_);if(!initializer.Initialize(impl_->controller,Impl::address))throw std::runtime_error("camera initialization failed");
    // Standalone cameras have no scene collection. The chapter binds it below.
    impl_->cameras[0]->state.At(0x2bc)=0;
}
GameCameraSystem::~GameCameraSystem()=default;
void GameCameraSystem::BindObstacleProbe(ObstacleProbe probe) {
    auto& main=*impl_->cameras[0];
    main.obstacle_probe=std::move(probe);
    // Original MainCamera callback identity, never a host function pointer.
    main.state.At(0x2bc)=main.obstacle_probe ? 0x5ec270u : 0u;
}
bool GameCameraSystem::HasObstacleProbe() const {
    return static_cast<bool>(impl_->cameras[0]->obstacle_probe);
}
void GameCameraSystem::SetCollision(bool enabled){for(unsigned i=0;i<2;++i)impl_->cameras[i]->state.At(0x1a8)=enabled;}
void GameCameraSystem::BindQuakeRandom(std::function<std::int32_t()> random){if(!random)throw std::invalid_argument("camera shake RNG missing");impl_->cameras[0]->random=std::move(random);}
void GameCameraSystem::InitializeQuake(float duration,float amplitude,float frequency){
    if(!std::isfinite(duration)||!std::isfinite(amplitude)||!std::isfinite(frequency))throw std::invalid_argument("invalid camera shake parameters");
    auto& c=*impl_->cameras[0];(void)c.parameters.InitializeParameters(c.state,std::bit_cast<std::uint32_t>(duration),std::bit_cast<std::uint32_t>(amplitude),std::bit_cast<std::uint32_t>(frequency));
}
void GameCameraSystem::SetQuakeActive(bool active){auto& c=*impl_->cameras[0];if(active&&!c.random)throw std::logic_error("original camera shake RNG is not bound");(void)c.parameters.SetActiveState(c.state,active?1u:0u);}
std::uint32_t GameCameraSystem::ActiveCollisionWord()const{return impl_->cameras[0]->state.At(0x1a8);}
void GameCameraSystem::SetActiveCollisionWord(std::uint32_t value){impl_->cameras[0]->state.At(0x1a8)=value;}
void GameCameraSystem::SetParameters(std::size_t index,Vector target,Vector angles,float distance){impl_->cameras.at(index)->Set(target,angles,distance);}
void GameCameraSystem::SetTarget(std::size_t index,Vector target){Finite(target);auto& c=*impl_->cameras.at(index);c.anchor=1;(void)c.parameters.SetLookAt(c.state,target,1);}
bool GameCameraSystem::SetMode(unsigned index){auto& s=*impl_;pal4::CameraControllerAccess access(s);pal4::CameraParameterSetters parameters(s);pal4::CameraModeConfiguration modes(parameters,access,s);return modes.SetModeByIndex(s.controller,Impl::address,index);}
unsigned GameCameraSystem::Mode() const{return impl_->controller.At(0xc0);}
void GameCameraSystem::SetYaw(float yaw){if(!std::isfinite(yaw))throw std::invalid_argument("invalid camera yaw");auto& c=*impl_->cameras[0];c.anchor=1;(void)c.parameters.SetFirstAngle(c.state,yaw,1);}
void GameCameraSystem::AdjustScriptAngles(Vector delta,bool keep_target) {
    Finite(delta);
    auto& camera=*impl_->cameras[0];
    camera.anchor=keep_target;
    (void)camera.parameters.AdjustAngles(camera.state,delta,camera.anchor);
}
void GameCameraSystem::SetExplorationDistance(float distance){
    if(!std::isfinite(distance) || distance<=0)throw std::invalid_argument("invalid camera distance");
    auto& camera=*impl_->cameras[0];camera.anchor=1;
    (void)camera.parameters.SetAnglesAndDistance(camera.state,ReadVector(camera.state,0x3c),distance,1);
}
void GameCameraSystem::ApplyPlayerInput(std::uint32_t scene_type,float yaw_delta,float pitch_delta,int distance_steps){
    // 0x4248C4 / 0x424AB4: TYPE 1 rooms have an authored angle and can be
    // open on the camera side. Keep zoom independent of player rotation.
    if(scene_type==1u){
        if(!distance_steps)return;
        yaw_delta=pitch_delta=0;
    }
    Orbit(yaw_delta,pitch_delta,distance_steps);
}
void GameCameraSystem::Orbit(float yaw_delta,float pitch_delta,int distance_steps){
    if(!std::isfinite(yaw_delta) || !std::isfinite(pitch_delta))
        throw std::invalid_argument("invalid camera orbit delta");
    auto& camera=*impl_->cameras[0];
    auto angles=ReadVector(camera.state,0x3c);
    // Legacy setters store negative orientations as positive wrapped angles.
    // Convert pitch back to a signed angle before applying the orbit limits.
    angles[0]=std::remainder(angles[0]+yaw_delta,360.f);
    if(pitch_delta){
        const float pitch=std::remainder(angles[1],360.f);
        angles[1]=std::clamp(pitch+pitch_delta,-89.f,89.f);
    }
    camera.anchor=1;
    if(distance_steps){
        const auto entry=0x4cu+20u*Mode();
        const auto base=std::bit_cast<float>(impl_->controller.At(entry));
        const float current=Read(camera.state,0x4c);
        const float tolerance=base*pal4::kCameraDistancePresetTolerance;
        const auto& presets=pal4::kCameraDistanceScales;
        int next;
        if(distance_steps>0){
            const auto farther=std::find_if(presets.begin(),presets.end(),
                [&](float scale){return base*scale>current+tolerance;});
            next=static_cast<int>(farther-presets.begin())+std::min(distance_steps,4)-1;
        }else{
            const auto nearer=std::find_if(presets.rbegin(),presets.rend(),
                [&](float scale){return base*scale<current-tolerance;});
            next=static_cast<int>(nearer.base()-presets.begin())+std::max(distance_steps,-4);
        }
        const float distance=base*presets[std::clamp(next,0,static_cast<int>(presets.size())-1)];
        if(distance!=current){
            (void)camera.parameters.SetAnglesAndDistance(camera.state,angles,distance,1);
            return;
        }
    }
    if(yaw_delta || pitch_delta)
        (void)camera.parameters.SetAllAngles(camera.state,angles,1);
}
bool GameCameraSystem::TracksBound() const{return impl_->tracks_bound;}
std::uint32_t GameCameraSystem::TaskWord(std::size_t index,std::uint32_t offset) const {
    if(offset<0x3c || offset>0x88 || offset%4)throw std::invalid_argument("invalid task camera word");
    return impl_->cameras.at(index)->state.At(offset);
}
void GameCameraSystem::TrackVector(std::size_t index,bool eye,Vector value,std::uint32_t mode) {
    Finite(value);if(mode>1)throw std::invalid_argument("invalid track camera anchor");
    auto& c=*impl_->cameras.at(index);c.anchor=mode;impl_->tracks_bound=true;
    const auto result=eye?c.parameters.SetEye(c.state,value,mode):c.parameters.SetLookAt(c.state,value,mode);
    if(!result)throw std::runtime_error("camera track vector failed");
}
void GameCameraSystem::TrackScalar(std::size_t index,unsigned parameter,float value,std::uint32_t mode) {
    if(!std::isfinite(value) || mode>1 || parameter>3)throw std::invalid_argument("invalid track camera scalar");
    auto& c=*impl_->cameras.at(index);c.anchor=mode;impl_->tracks_bound=true;
    if(parameter==0)(void)c.parameters.SetFirstAngle(c.state,value,mode);
    else if(parameter==1)(void)c.parameters.SetSecondAngle(c.state,value,mode);
    else if(parameter==2)(void)c.parameters.SetThirdAngle(c.state,value,mode);
    else if(!c.parameters.SetDistance(c.state,value,mode))throw std::runtime_error("camera track distance failed");
}
void GameCameraSystem::Update(float elapsed,const Scene& world) {
    UpdateCamera(0,elapsed,world);
}
void GameCameraSystem::UpdateCamera(std::size_t index,float elapsed,const Scene& world) {
    if(!std::isfinite(elapsed) || elapsed<0)throw std::invalid_argument("invalid game camera frame time");
    auto& c=impl_->cameras.at(index);
    c->world=&world;
    try {
        (void)c->animation.Update(c->state,elapsed);
        (void)c->matrix.Update(c->state,c->anchor);
    } catch(...) {
        c->world=nullptr;
        throw;
    }
    c->world=nullptr;
}
GameCameraPose GameCameraSystem::Pose(std::size_t index) const {
    const auto& s=impl_->cameras.at(index)->state;
    return {ReadVector(s,0x68),ReadVector(s,0x74),ReadVector(s,0x5c),ReadVector(s,0x80),ReadVector(s,0x50),ReadVector(s,0x3c),Read(s,0x4c),Read(s,0x48),s.At(0x1a8)!=0};
}
std::array<std::uint32_t,24> GameCameraSystem::EnvironmentSegmentWords(std::size_t index) const {
    const auto& state=impl_->cameras.at(index)->state;std::array<std::uint32_t,24> result{};
    for(std::size_t i=0;i<result.size();++i)result[i]=state.At(0x1c0u+i*4u);
    return result;
}
namespace {
std::array<float,2> CameraViewWindow(float aspect,float scale,GameCameraFit fit) {
    if(!std::isfinite(aspect) || aspect<=0)throw std::invalid_argument("invalid camera aspect");
    constexpr float authoredAspect=4.f/3.f;
    if(fit==GameCameraFit::preserve_vertical_widescreen && aspect>authoredAspect){
        const float height=scale/authoredAspect;
        return {height*aspect,height};
    }
    return {aspect>1?scale:scale*aspect,aspect>1?scale/aspect:scale};
}
}
RenderCamera GameCameraSystem::RenderPose(float aspect,std::size_t index,GameCameraFit fit) const {
    const auto pose=Pose(index);RenderCamera camera;
    camera.eye=pose.eye;camera.right=pose.right;camera.up=pose.up;camera.at=pose.forward;
    camera.nearPlane=impl_->config.near_clip;camera.farPlane=fit==GameCameraFit::preserve_vertical_widescreen
        ?quality::farPlane(impl_->config.far_clip):impl_->config.far_clip;
    camera.viewWindow=CameraViewWindow(aspect,impl_->config.view_scale,fit);
    return camera;
}
std::array<float,16> GameCameraSystem::Matrix(float aspect,std::size_t index,GameCameraFit fit) const {
    const auto p=Pose(index);const auto config=impl_->config;
    const std::array<float,16> view{p.right[0],p.up[0],p.forward[0],0,p.right[1],p.up[1],p.forward[1],0,p.right[2],p.up[2],p.forward[2],0,-Dot(p.right,p.eye),-Dot(p.up,p.eye),-Dot(p.forward,p.eye),1};
    const auto [x,y]=CameraViewWindow(aspect,config.view_scale,fit);
    const auto n=config.near_clip,f=fit==GameCameraFit::preserve_vertical_widescreen
        ?quality::farPlane(config.far_clip):config.far_clip;
    // RwCamera公开viewMatrix把frame right映射到屏幕左侧；SDK探针：+X投影0.4，中心0.5。
    // OpenGL保留原世界/相机姿态，仅在投影中转换X方向及深度[-1,1]。
    const std::array<float,16> projection{-1/x,0,0,0,0,1/y,0,0,0,0,(f+n)/(f-n),1,0,0,-2*f*n/(f-n),0};
    std::array<float,16> result{};for(unsigned col=0;col<4;++col)for(unsigned row=0;row<4;++row)for(unsigned k=0;k<4;++k)result[col*4+row]+=projection[k*4+row]*view[col*4+k];return result;
}
void WriteGameCameraReport(std::ostream& output,const GameCameraSystem& cameras) {
    output<<"{\"original_matrix_bound\":true,\"static_world_collision_bound\":true,\"dynamic_collision_bound\":"<<(cameras.HasObstacleProbe()?"true":"false")<<",\"camera_tracks_bound\":"<<(cameras.TracksBound()?"true":"false")<<",\"mode\":"<<cameras.Mode()<<",\"cameras\":[";
    for(unsigned i=0;i<4;++i){
        if(i)output<<',';
        const auto p=cameras.Pose(i);
        output<<"{\"collision\":"<<(p.collision?"true":"false")<<",\"distance\":"<<p.distance
            <<",\"requested_distance\":"<<p.requested_distance
            <<",\"distance_bits\":"<<std::bit_cast<std::uint32_t>(p.distance)
            <<",\"requested_distance_bits\":"<<std::bit_cast<std::uint32_t>(p.requested_distance);
        const auto vector=[&](const char* name,const std::array<float,3>& value){
            output<<",\""<<name<<"\":["<<value[0]<<','<<value[1]<<','<<value[2]<<']';
            output<<",\""<<name<<"_bits\":["<<std::bit_cast<std::uint32_t>(value[0])<<','
                <<std::bit_cast<std::uint32_t>(value[1])<<','<<std::bit_cast<std::uint32_t>(value[2])<<']';
        };
        vector("eye",p.eye);vector("target",p.target);vector("angles",p.angles);
        vector("right",p.right);vector("up",p.up);vector("forward",p.forward);
        if(i==0){const auto words=cameras.EnvironmentSegmentWords(i);output<<",\"environment_segment_bits\":[";
            for(std::size_t n=0;n<words.size();++n){if(n)output<<',';output<<words[n];}output<<']';}
        output<<'}';
    }
    output<<"]}";if(!output)throw std::runtime_error("cannot write camera report");
}
} // namespace pal4::portable
