#include "render/librw/librw_device.h"
#include "texture_pass.h"
#include "texture_pixels.h"
#include "shadow_mask_pass.h"
#include "shadow_projection_pass.h"
#include "core/characters/actor_renderer.h"
#include "core/compat/rw_math_compat.h"
#include "camera_runtime_state.h"
#include "async_gpu_timer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>
#include <exception>
#include <bit>
#include <stdexcept>

namespace pal4::graphics {
namespace {
bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
bool glSucceeded(std::string& error, const char* operation) {
    const auto code = glGetError();
    if (code == GL_NO_ERROR) return true;
    return fail(error, std::string(operation) + ": GL error " + std::to_string(code));
}
std::string glString(GLenum name) {
    const auto* value = glGetString(name);
    return value ? reinterpret_cast<const char*>(value) : "";
}

struct TargetData {
    rw::Raster* color{};
    rw::Raster* depth{};
    ~TargetData(){
        if(depth)depth->destroy();
        if(color)color->destroy();
    }
};
class OwnedTarget final:public portable::RenderTexture {
public:
    // Release native objects before the engine lease. Device selection holds
    // only data, never this facade, so no device/target ownership cycle exists.
    std::shared_ptr<LibrwDevice> device;
    std::shared_ptr<TargetData> data;
    portable::RenderTextureOptions descriptor;
    const portable::RenderTextureOptions& options()const override{return descriptor;}
    portable::RenderTexturePixels CapturePixels()const override;
    void RestorePixels(const portable::RenderTexturePixels&)override;
};
portable::RenderTexturePixels OwnedTarget::CapturePixels()const{
    if(!device->resourceChangesAllowed())throw std::logic_error("render texture capture requires idle current device");
    return CaptureTexturePixels(*data->color,descriptor);
}
void OwnedTarget::RestorePixels(const portable::RenderTexturePixels& saved){
    if(!device->resourceChangesAllowed())throw std::logic_error("render texture restoration requires idle current device");
    RestoreTexturePixels(*data->color,descriptor,saved);
}
} // namespace

namespace {
struct TimerApi {
    std::uint32_t Create(){GLuint query{};glGenQueries(1,&query);return query;}
    void Delete(std::uint32_t query){glDeleteQueries(1,&query);}
    void Begin(std::uint32_t query){glBeginQuery(GL_TIME_ELAPSED,query);}
    void End(){glEndQuery(GL_TIME_ELAPSED);}
    bool Available(std::uint32_t query){GLint ready{};glGetQueryObjectiv(query,GL_QUERY_RESULT_AVAILABLE,&ready);return ready!=0;}
    std::uint64_t Result(std::uint32_t query){GLuint64 value{};glGetQueryObjectui64v(query,GL_QUERY_RESULT,&value);return value;}
};
}
struct LibrwDevice::Impl {
    rw::Camera::FrustumNormalCallback previousFrustumNormal{};
    rw::Camera::FrustumPointCallback previousFrustumPoint{};
    bool borrowedContext{},abandoned{};
    bool initialized{}, opened{}, started{}, updating{}, frameReady{};
    bool projecting{};
    std::function<bool()> context_current;
    rw::World* world{};
    rw::Light* ambient{};
    rw::Camera* camera{};
    rw::Frame* frame{};
    rw::Raster* color{};
    rw::Raster* depth{};
    DeviceInfo info;
    CameraPose pose;
    int mainWidth{},mainHeight{};
    std::shared_ptr<TargetData> selectedTarget;
    AsyncGpuTimer<TimerApi> timer;
    bool measuring{};
    std::chrono::steady_clock::time_point submissionBegin;
    void beginCameraUpdate(){
        camera->beginUpdate();
        if(info.d3d9SampleCenters){
            // D3D9 samples integer window coordinates; OpenGL samples half-integers.
            // Convert homogeneous clip coordinates at the GPU projection boundary:
            // x += w/viewportWidth, y -= w/viewportHeight (top-down image moves +.5).
            // beginUpdate regenerates devProj every frame, so correction cannot
            // accumulate. Both library world and skin shaders consume this matrix.
            std::array<float,16> projection{};
            static_assert(sizeof projection==sizeof camera->devProj);
            std::memcpy(projection.data(),&camera->devProj,sizeof projection);
            for(unsigned column=0;column<4;++column){
                projection[column*4]+=projection[column*4+3]/info.width;
                projection[column*4+1]-=projection[column*4+3]/info.height;
            }
            std::memcpy(&camera->devProj,projection.data(),sizeof projection);
            rw::gl3::setProjectionMatrix(projection.data());
        }
    }
    void finishTiming(){
        if(!measuring)return;
        timer.End();
        info.cpuSubmissionMilliseconds=std::chrono::duration<double,std::milli>(
            std::chrono::steady_clock::now()-submissionBegin).count();
        measuring=false;
    }
    void pollTiming(){timer.Poll([this](std::uint64_t ns){info.gpuRenderMilliseconds=static_cast<double>(ns)/1e6;++info.timingSamples;});}
};

LibrwDevice::LibrwDevice() : impl_(std::make_unique<Impl>()) {}
LibrwDevice::~LibrwDevice() { shutdown(); }
bool LibrwDevice::contextCurrent()const{return !impl_->abandoned && impl_->context_current && impl_->context_current();}
bool LibrwDevice::contextAbandoned()const noexcept{return impl_->abandoned;}
bool LibrwDevice::frameActive()const{return impl_->updating;}
bool LibrwDevice::resourceChangesAllowed()const{return contextCurrent()&&impl_->camera&&!impl_->updating&&!impl_->frameReady&&!impl_->projecting;}
portable::RenderCameraRuntimeState LibrwDevice::CaptureCameraRuntimeState()const{
    const auto& d=*impl_;
    if(!contextCurrent()||!d.camera||d.updating||d.frameReady||d.selectedTarget)
        throw std::logic_error("camera checkpoint requires idle current main target after presentation");
    if((rw::engine->currentCamera&&rw::engine->currentCamera!=d.camera)||(rw::engine->currentWorld&&rw::engine->currentWorld!=d.world))
        throw std::logic_error("camera checkpoint has an uncoordinated active camera/world");
    portable::RenderCameraRuntimeState s;
    static_cast<portable::RenderCameraNumericState&>(s)=camera_state::CaptureNumeric(*d.camera);
    s.pose=d.pose;s.d3d9_sample_centers=d.info.d3d9SampleCenters;
    s.fog=sceneFogState();
    s.width=d.info.width;s.height=d.info.height;s.current_camera=rw::engine->currentCamera!=nullptr;s.current_world=rw::engine->currentWorld!=nullptr;
    if(d.ambient){const auto& c=d.ambient->color;s.ambient=std::array{std::bit_cast<std::uint32_t>(c.red),std::bit_cast<std::uint32_t>(c.green),std::bit_cast<std::uint32_t>(c.blue),std::bit_cast<std::uint32_t>(c.alpha)};}
    return s;
}
void LibrwDevice::ValidateCameraRuntimeState(const portable::RenderCameraRuntimeState& s)const{
    const auto& d=*impl_;
    if(!contextCurrent()||!d.camera||d.updating||d.frameReady||d.selectedTarget)
        throw std::logic_error("camera restoration requires idle current main target after presentation");
    if(s.width!=d.info.width||s.height!=d.info.height||s.ambient.has_value()!=bool(d.ambient))
        throw std::logic_error("camera restoration requires matching target dimensions and coordinated ambient owner");
    camera_state::ValidateNumeric(s);
    camera_state::ValidateComposition(s);
}
void LibrwDevice::ApplyCameraRuntimeState(const portable::RenderCameraRuntimeState& s)noexcept{
    auto& d=*impl_;camera_state::ApplyNumeric(*d.camera,s);d.pose=s.pose;d.info.d3d9SampleCenters=s.d3d9_sample_centers;
    const auto& p=s.fog.parameters;
    // Entire checkpoint has been validated. These public cache setters do not
    // allocate, issue GL commands, advance cameras or invoke game callbacks.
    (void)rw::gl3::setFragmentFog({static_cast<rw::gl3::FragmentFogMode>(static_cast<int>(s.fog.mode)-1),std::bit_cast<float>(p[0]),std::bit_cast<float>(p[1]),std::bit_cast<float>(p[2]),std::bit_cast<float>(p[3])});
    const auto& c=s.fog.color;rw::SetRenderState(rw::FOGCOLOR,std::uint32_t(c[0])|(std::uint32_t(c[1])<<8)|(std::uint32_t(c[2])<<16)|(std::uint32_t(c[3])<<24));
    rw::SetRenderState(rw::FOGENABLE,s.fog.enabled?1:0);
    if(s.ambient){const auto& c=*s.ambient;d.ambient->color={std::bit_cast<float>(c[0]),std::bit_cast<float>(c[1]),std::bit_cast<float>(c[2]),std::bit_cast<float>(c[3])};}
    rw::engine->currentCamera=s.current_camera?d.camera:nullptr;rw::engine->currentWorld=s.current_world?d.world:nullptr;
}
void LibrwDevice::abandonContext() noexcept {
    auto& d=*impl_;
    if(!d.initialized || d.abandoned)return;
    d.abandoned=true;
    d.measuring=false;
    d.timer.Reset(true); // Native context destruction already reclaims its GPU objects.
    rw::gl3::notifyContextLost();
}

bool LibrwDevice::initializeEngine(rw::EngineOpenParams& params,bool borrowed,
                                     std::string driver,std::function<bool()> current,std::string& error) {
    error.clear();auto& d=*impl_;
    if(d.initialized || rw::Engine::state!=rw::Engine::Dead)
        return fail(error,"Device requires an unused process-wide librw engine");
    if(params.width<=0 || params.height<=0 || !current || (borrowed && !current()))
        return fail(error,"device requires valid dimensions and its current context");
    d.context_current=std::move(current);d.borrowedContext=borrowed;
    d.info.width=d.mainWidth=params.width;d.info.height=d.mainHeight=params.height;
    if (!rw::Engine::init()) return fail(error, "librw Engine::init failed");
    d.initialized = true;
    d.previousFrustumNormal=rw::Camera::frustumNormalCallback;
    d.previousFrustumPoint=rw::Camera::frustumPointCallback;
    rw::Camera::frustumPointCallback=[](const rw::Matrix& matrix,const rw::V3d& point){
        const std::array<float,16> values{
            matrix.right.x,matrix.right.y,matrix.right.z,0,
            matrix.up.x,matrix.up.y,matrix.up.z,0,
            matrix.at.x,matrix.at.y,matrix.at.z,0,
            matrix.pos.x,matrix.pos.y,matrix.pos.z,1};
        const auto out=portable::rw_math::TransformPoint(values,{point.x,point.y,point.z});
        return rw::V3d{out[0],out[1],out[2]};
    };
    rw::Camera::frustumNormalCallback=[](const rw::V3d& value){
        portable::rw_math::Vector3 out;
        (void)portable::rw_math::Normalize(out,{value.x,value.y,value.z});
        return rw::V3d{out[0],out[1],out[2]};
    };
    rw::registerMeshPlugin();
    rw::registerHAnimPlugin();
    rw::registerSkinPlugin();
    rw::registerMatFXPlugin();
    rw::registerUVAnimPlugin();
    rw::registerUserDataPlugin();
    if (!rw::Engine::open(&params)) {
        shutdown();
        return fail(error, "librw Engine::open failed");
    }
    d.opened = true;
    // Platform adapters expose mode zero as a nonexclusive render target.
    rw::VideoMode mode{};
    if (!rw::Engine::getVideoModeInfo(&mode, 0) || (mode.flags & rw::VIDEOMODEEXCLUSIVE) ||
        !rw::Engine::setVideoMode(0)) {
        shutdown();
        return fail(error, "librw nonexclusive video mode selection failed");
    }
    if (!rw::Engine::start()) {
        shutdown();
        return fail(error, "librw Engine::start failed");
    }
    d.started = true;
    if(!d.context_current() || !glGetString(GL_VERSION)){
        shutdown();return fail(error,"librw start did not retain the host context");
    }
    d.info.videoDriver=std::move(driver);
    d.info.vendor = glString(GL_VENDOR);
    d.info.renderer = glString(GL_RENDERER);
    d.info.version = glString(GL_VERSION);
    // Desktop entry points can remain loaded across API/context generations.
    // ES requires its disjoint-timer extension path, not a desktop pointer.
    if(!d.info.version.starts_with("OpenGL ES") && glad_glGetQueryObjectui64v){
        d.info.gpuTimerAvailable=d.timer.Initialize();
    }
    d.world = rw::World::create();
    d.camera = rw::Camera::create();
    d.frame = rw::Frame::create();
    d.color = rw::Raster::create(params.width, params.height, 32, rw::Raster::CAMERA);
    d.depth = rw::Raster::create(params.width, params.height, 24, rw::Raster::ZBUFFER);
    if (!d.world || !d.camera || !d.frame || !d.color || !d.depth) {
        shutdown();
        return fail(error, "librw world/camera/frame/raster allocation failed");
    }
    d.camera->setFrame(d.frame);
    d.camera->frameBuffer = d.color;
    d.camera->zBuffer = d.depth;
    d.world->addCamera(d.camera);
    if (!setCamera(CameraPose{}, error) || !glSucceeded(error, "device initialization")) {
        shutdown();
        return false;
    }
    return true;
}

void LibrwDevice::shutdown() {
    auto& d = *impl_;
    if(d.measuring)d.finishTiming();
    d.timer.Reset();
    if (d.updating && d.camera) d.camera->endUpdate();
    d.updating = d.frameReady = false;
    if (d.camera) {
        if (d.camera->world) d.camera->world->removeCamera(d.camera);
        d.camera->setFrame(nullptr);
        d.camera->frameBuffer = d.camera->zBuffer = nullptr;
        d.camera->destroy();
        d.camera = nullptr;
    }
    d.selectedTarget.reset();
    if (d.frame) { d.frame->destroy(); d.frame = nullptr; }
    if (d.depth) { d.depth->destroy(); d.depth = nullptr; }
    if (d.color) { d.color->destroy(); d.color = nullptr; }
    if(d.ambient){d.world->removeLight(d.ambient);d.ambient->destroy();d.ambient=nullptr;}
    if (d.world) { d.world->destroy(); d.world = nullptr; }
    if (d.started) { rw::Engine::stop(); d.started = false; }
    if (d.opened) { rw::Engine::close(); d.opened = false; }
    if (d.initialized) {
        rw::Camera::frustumNormalCallback=d.previousFrustumNormal;
        rw::Camera::frustumPointCallback=d.previousFrustumPoint;
        rw::Engine::term();d.initialized=false;
    }
}

bool LibrwDevice::useFramebuffer(std::uint32_t framebuffer,int width,int height,std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(!d.camera || d.updating || d.frameReady || d.selectedTarget)return fail(error,"framebuffer selection requires an idle main target");
    if(!rw::gl3::setCameraFramebuffer(d.color,framebuffer,width,height))
        return fail(error,"invalid borrowed framebuffer or dimensions");
    d.info.width=d.mainWidth=width;d.info.height=d.mainHeight=height;return true;
}
std::unique_ptr<portable::RenderTexture> LibrwDevice::createRenderTexture(const portable::RenderTextureOptions& options,std::string& error){
    error.clear();auto& d=*impl_;
    if(!contextCurrent() || !d.camera || d.updating || d.frameReady){fail(error,"render texture allocation requires an idle current device");return {};}
    if(options.width<=0 || options.height<=0 ||
       (options.format!=portable::RenderTextureFormat::rgb8 && options.format!=portable::RenderTextureFormat::rgba8)){
        fail(error,"invalid render texture dimensions or format");return {};
    }
    GLint maximum{};glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);
    GLint depthMaximum{};glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE,&depthMaximum);
    if(options.width>std::min(maximum,depthMaximum) || options.height>std::min(maximum,depthMaximum)){
        fail(error,"render texture exceeds device limits");return {};
    }
    auto lease=weak_from_this().lock();
    if(!lease){fail(error,"render texture requires a backend-owned device");return {};}
    auto result=std::make_unique<OwnedTarget>();result->device=std::move(lease);
    result->descriptor=options;result->data=std::make_shared<TargetData>();
    result->data->color=rw::Raster::create(options.width,options.height,32,static_cast<int>(rw::Raster::CAMERATEXTURE) |
        (options.format==portable::RenderTextureFormat::rgba8?rw::Raster::C8888:rw::Raster::C888));
    result->data->depth=rw::Raster::create(options.width,options.height,24,rw::Raster::ZBUFFER);
    if(!result->data->color || !result->data->depth || !glSucceeded(error,"render texture allocation")){
        if(error.empty())fail(error,"render texture raster allocation failed");
        return {};
    }
    return result;
}
bool LibrwDevice::setRenderTarget(portable::RenderTexture* target,std::string& error){
    error.clear();auto& d=*impl_;
    if(!contextCurrent() || !d.camera || d.updating || d.frameReady)
        return fail(error,"render target selection requires an idle current device with no pending frame");
    auto* owned=dynamic_cast<OwnedTarget*>(target);
    if(target && (!owned || owned->device.get()!=this))return fail(error,"render texture belongs to another backend/device");
    // Detach before dropping the selected resource, including when its public
    // facade has already been destroyed by the caller.
    d.camera->frameBuffer=owned?owned->data->color:d.color;
    d.camera->zBuffer=owned?owned->data->depth:d.depth;
    d.info.width=owned?owned->descriptor.width:d.mainWidth;
    d.info.height=owned?owned->descriptor.height:d.mainHeight;
    d.selectedTarget=owned?owned->data:nullptr;
    return true;
}
bool LibrwDevice::downsampleTexture(portable::RenderTexture& destination,portable::RenderTexture& source,std::string& error){
    return processTexture(destination,source,false,0,error);
}
bool LibrwDevice::filterTexture(portable::RenderTexture& first,portable::RenderTexture& auxiliary,std::uint32_t iterations,std::string& error){
    return processTexture(first,auxiliary,true,iterations,error);
}
bool LibrwDevice::processShadowTexture(rw::Camera& camera,portable::RenderTexture& first,portable::RenderTexture& second,bool repeated,std::uint32_t iterations,std::string& error){
    return processTexture(first,second,repeated,iterations,error,&camera);
}
bool LibrwDevice::processTexture(portable::RenderTexture& first,portable::RenderTexture& second,bool repeated,std::uint32_t iterations,std::string& error,rw::Camera* auxiliary){
    error.clear();auto& d=*impl_;
    if(!contextCurrent() || !d.camera || d.updating || d.frameReady)
        return fail(error,"texture processing requires an idle current device with no pending frame");
    auto* a=dynamic_cast<OwnedTarget*>(&first);auto* b=dynamic_cast<OwnedTarget*>(&second);
    if(!a || !b || a->device.get()!=this || b->device.get()!=this || a==b)
        return fail(error,"texture processing requires two distinct same-device targets");
    if(a->descriptor.width!=a->descriptor.height || b->descriptor.width!=b->descriptor.height ||
       (repeated && a->descriptor.width!=b->descriptor.width))
        return fail(error,"original texture pass requires square surfaces and equal filter dimensions");
    if(d.borrowedContext)rw::gl3::restoreDeviceState();
    // librw EndUpdate leaves these process-wide cursors set. A resource-owned
    // auxiliary camera must not escape the synchronous pass or leave a cursor
    // pointing at a camera later retired by enable/disable.
    struct RestoreCurrent {
        rw::Camera* camera=rw::engine->currentCamera;rw::World* world=rw::engine->currentWorld;
        ~RestoreCurrent(){rw::engine->currentCamera=camera;rw::engine->currentWorld=world;}
    } restoreCurrent;
    RenderLibrwTexturePass(auxiliary?*auxiliary:*d.camera,{a->data->color,a->data->depth},{b->data->color,b->data->depth},
                          repeated,iterations,d.info.d3d9SampleCenters);
    return glSucceeded(error,"original camera texture pass");
}
bool LibrwDevice::renderShadowMask(portable::RenderTexture& target,portable::ActorRenderer& actor,const CameraPose& pose,std::string& error){
    error.clear();auto& d=*impl_;
    if(!contextCurrent() || !d.camera || d.updating || d.frameReady)
        return fail(error,"shadow mask requires an idle current device with no pending frame");
    auto* owned=dynamic_cast<OwnedTarget*>(&target);
    if(!owned || owned->device.get()!=this)return fail(error,"shadow mask target belongs to another device");
    if(owned->descriptor.format!=portable::RenderTextureFormat::rgb8)
        return fail(error,"ordinary original shadow mask requires an opaque RGB target");
    const auto savedPose=d.pose;auto* savedColor=d.camera->frameBuffer;auto* savedDepth=d.camera->zBuffer;
    const auto width=d.info.width,height=d.info.height;
    if(!setCamera(pose,error))return false;
    d.camera->frameBuffer=owned->data->color;d.camera->zBuffer=owned->data->depth;
    d.info.width=owned->descriptor.width;d.info.height=owned->descriptor.height;
    const auto restore=[&]{
        d.camera->frameBuffer=savedColor;d.camera->zBuffer=savedDepth;d.info.width=width;d.info.height=height;
        std::string ignored;(void)setCamera(savedPose,ignored);
    };
    try{
        if(d.borrowedContext)rw::gl3::restoreDeviceState();
        RenderLibrwShadowMask(*d.camera,[&]{d.beginCameraUpdate();d.updating=true;},
            [&]{d.camera->endUpdate();d.updating=false;},[&]{actor.Render();});
        restore();return glSucceeded(error,"original actor shadow mask");
    }catch(const std::exception& exception){restore();return fail(error,exception.what());}
    catch(...){restore();throw;}
}
bool LibrwDevice::renderShadowProjection(portable::RenderTexture& target,const portable::ShadowProjectionInput& input,
    const portable::ShadowProjectionQuery& query,portable::ShadowProjectionStats& output,std::string& error){
    error.clear();auto& d=*impl_;
    if(!contextCurrent()||!d.camera||!d.updating||d.projecting||rw::engine->currentCamera!=d.camera)
        return fail(error,"shadow projection requires an active current main frame without reentry");
    auto* owned=dynamic_cast<OwnedTarget*>(&target);
    if(!owned||owned->device.get()!=this)return fail(error,"shadow projection mask belongs to another device");
    if(owned->descriptor.format!=portable::RenderTextureFormat::rgb8||owned->descriptor.width!=owned->descriptor.height)
        return fail(error,"shadow projection requires an opaque square RGB mask");
    if(owned->data->color==d.camera->frameBuffer)return fail(error,"shadow projection cannot sample its current render target");
    if(!query)return fail(error,"shadow projection requires an actual world BOX query");
    // Keep actual source data and its device alive across synchronous callbacks,
    // including retirement of the caller's public texture/backend facades.
    const auto deviceLease=owned->device;const auto source=owned->data;d.projecting=true;
    struct Reset{bool& value;~Reset(){value=false;}} reset{d.projecting};
    try{
        const auto result=RenderLibrwShadowProjection(*source->color,input,query);
        if(!glSucceeded(error,"original world shadow projection"))return false;
        output=result;return true;
    }catch(const std::exception& exception){return fail(error,exception.what());}
}
bool LibrwDevice::setCamera(const CameraPose& pose, std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d = *impl_;
    if (!d.camera || d.updating) return fail(error, "setCamera requires an idle initialized device");
    const auto finite = [](const std::array<float,3>& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); };
    if (!finite(pose.eye) || !finite(pose.right) || !finite(pose.up) || !finite(pose.at) ||
        !std::isfinite(pose.nearPlane) || !std::isfinite(pose.farPlane) ||
        !std::isfinite(pose.viewWindow[0]) || !std::isfinite(pose.viewWindow[1]) ||
        pose.nearPlane <= 0 || pose.farPlane <= pose.nearPlane ||
        pose.viewWindow[0] <= 0 || pose.viewWindow[1] <= 0)
        return fail(error, "camera pose contains invalid values or clipping/view-window limits");
    if(pose.projection!=portable::RenderProjection::perspective && pose.projection!=portable::RenderProjection::parallel)
        return fail(error,"invalid camera projection");
    d.camera->setProjection(pose.projection==portable::RenderProjection::parallel?rw::Camera::PARALLEL:rw::Camera::PERSPECTIVE);
    rw::Matrix matrix{};
    matrix.setIdentity();
    matrix.right = {pose.right[0],pose.right[1],pose.right[2]};
    matrix.up = {pose.up[0],pose.up[1],pose.up[2]};
    matrix.at = {pose.at[0],pose.at[1],pose.at[2]};
    matrix.pos = {pose.eye[0],pose.eye[1],pose.eye[2]};
    matrix.update();
    d.frame->transform(&matrix, rw::COMBINEREPLACE);
    d.camera->setNearPlane(pose.nearPlane);
    d.camera->setFarPlane(pose.farPlane);
    const rw::V2d viewWindow{pose.viewWindow[0],pose.viewWindow[1]};
    d.camera->setViewWindow(&viewWindow);
    d.pose=pose;
    return true;
}

bool LibrwDevice::classifySphere(const std::array<float,4>& sphere,portable::SphereVisibility& result,std::string& error){
    error.clear();if(!contextCurrent())return fail(error,"sphere query requires its current context");
    const auto& d=*impl_;if(!d.camera || !d.updating)return fail(error,"sphere query requires an active camera frame");
    for(float v:sphere)if(!std::isfinite(v))return fail(error,"sphere query contains non-finite data");
    if(sphere[3]<0)return fail(error,"sphere query radius is negative");
    const rw::Sphere value{{sphere[0],sphere[1],sphere[2]},sphere[3]};
    const auto classification=d.camera->frustumTestSphere(&value);
    switch(classification){
    case rw::Camera::SPHEREOUTSIDE:result=portable::SphereVisibility::outside;return true;
    case rw::Camera::SPHEREBOUNDARY:result=portable::SphereVisibility::boundary;return true;
    case rw::Camera::SPHEREINSIDE:result=portable::SphereVisibility::inside;return true;
    default:return fail(error,"librw returned an invalid sphere classification");
    }
}

bool LibrwDevice::setAmbientLight(const std::array<float,4>& rgba,std::string& error){
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(!d.world || d.updating)return fail(error,"ambient light requires an idle device");
    for(float value:rgba)if(!std::isfinite(value) || value<0)return fail(error,"invalid ambient light color");
    if(!d.ambient){
        d.ambient=rw::Light::create(rw::Light::AMBIENT);
        if(!d.ambient)return fail(error,"ambient light allocation failed");
        d.world->addLight(d.ambient);
    }
    d.ambient->color={rgba[0],rgba[1],rgba[2],rgba[3]};
    return true;
}
std::optional<std::array<float,4>> LibrwDevice::ambientLight()const{
    if(!resourceChangesAllowed())throw std::logic_error("ambient light query requires an idle device");
    if(!impl_->ambient)return {};
    const auto& c=impl_->ambient->color;return std::array<float,4>{c.red,c.green,c.blue,c.alpha};
}
portable::RenderFogRuntimeState LibrwDevice::sceneFogState()const{
    if(!contextCurrent()||!impl_->camera||impl_->projecting)throw std::logic_error("scene fog state requires its current initialized device");
    const auto fog=rw::gl3::getFragmentFog();portable::RenderFogRuntimeState result;
    result.mode=static_cast<portable::RenderFogMode>(static_cast<int>(fog.mode)+1);
    result.parameters={std::bit_cast<std::uint32_t>(fog.start),std::bit_cast<std::uint32_t>(fog.end),std::bit_cast<std::uint32_t>(fog.density),std::bit_cast<std::uint32_t>(fog.factor)};
    const auto color=rw::GetRenderState(rw::FOGCOLOR);
    result.color={std::uint8_t(color),std::uint8_t(color>>8),std::uint8_t(color>>16),std::uint8_t(color>>24)};
    result.enabled=rw::GetRenderState(rw::FOGENABLE)!=0;return result;
}
bool LibrwDevice::setSceneFogState(const portable::RenderFogRuntimeState& state,std::string& error){
    if(!contextCurrent()||!impl_->updating||impl_->projecting)return fail(error,"scene fog state requires the active main frame");
    try{camera_state::ValidateFog(state);}catch(const std::exception& e){return fail(error,e.what());}
    const auto& p=state.parameters;
    if(!rw::gl3::setFragmentFog({static_cast<rw::gl3::FragmentFogMode>(static_cast<int>(state.mode)-1),std::bit_cast<float>(p[0]),std::bit_cast<float>(p[1]),std::bit_cast<float>(p[2]),std::bit_cast<float>(p[3])}))return fail(error,"librw fragment fog validation failed");
    const auto& c=state.color;rw::SetRenderState(rw::FOGCOLOR,std::uint32_t(c[0])|(std::uint32_t(c[1])<<8)|(std::uint32_t(c[2])<<16)|(std::uint32_t(c[3])<<24));
    rw::SetRenderState(rw::FOGENABLE,state.enabled?1:0);error.clear();return true;
}

bool LibrwDevice::clearAmbientLight(std::string& error){
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(!d.world || d.updating || d.frameReady || d.selectedTarget)return fail(error,"ambient light retirement requires an idle main target");
    if(d.ambient){d.world->removeLight(d.ambient);d.ambient->destroy();d.ambient=nullptr;}
    return true;
}

bool LibrwDevice::setSampleCenters(SampleCenters convention,std::string& error){
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(!d.camera||d.updating)return fail(error,"sample-center convention requires an idle initialized device");
    if(convention!=SampleCenters::opengl&&convention!=SampleCenters::d3d9)
        return fail(error,"invalid sample-center convention");
    d.info.d3d9SampleCenters=convention==SampleCenters::d3d9;
    return true;
}

bool LibrwDevice::beginFrame(const std::array<std::uint8_t, 4>& clear, std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d = *impl_;
    if (!d.camera || d.updating) return fail(error, "beginFrame requires an idle initialized device");
    if(d.borrowedContext)rw::gl3::restoreDeviceState();
    d.submissionBegin=std::chrono::steady_clock::now();
    d.pollTiming();
    (void)d.timer.Begin();d.measuring=true;
    rw::RGBA color{clear[0], clear[1], clear[2], clear[3]};
    d.camera->clear(&color, rw::Camera::CLEARIMAGE | rw::Camera::CLEARZ);
    d.beginCameraUpdate();
    d.updating = true;
    d.frameReady = false;
    ++d.info.framesBegun;
    return glSucceeded(error, "beginFrame");
}

bool LibrwDevice::resumeAfterExternalDraw(std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(d.projecting)return fail(error,"external draw handoff during shadow projection");
    if(!d.updating)return fail(error,"external draw handoff requires an active frame");
    d.camera->endUpdate();
    rw::gl3::restoreDeviceState();
    d.beginCameraUpdate();
    return glSucceeded(error,"external draw handoff");
}

bool LibrwDevice::restoreAfterExternalRenderer(std::string& error) {
    error.clear();
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(!d.camera || d.projecting)return fail(error,"external renderer handoff requires an initialized device outside auxiliary passes");
    if(d.updating)return resumeAfterExternalDraw(error);
    rw::gl3::restoreDeviceState();
    return glSucceeded(error,"idle external renderer handoff");
}

bool LibrwDevice::captureRgba(std::vector<std::uint8_t>& pixels, std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d = *impl_;
    if(d.projecting)return fail(error,"capture during shadow projection callback");
    if (!d.updating) return fail(error, "captureRgba requires an active frame");
    d.finishTiming(); // Exclude blocking framebuffer readback from render time.
    pixels.resize(static_cast<std::size_t>(d.info.width) * d.info.height * 4);
    GLint alignment = 4;
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glFinish();
    glReadPixels(0, 0, d.info.width, d.info.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    if (!glSucceeded(error, "RGBA framebuffer capture")) return false;
    const std::size_t rowBytes = d.info.width * 4;
    for (int y = 0; y < d.info.height / 2; ++y) {
        auto first = pixels.begin() + static_cast<std::size_t>(y) * rowBytes;
        auto last = pixels.begin() + static_cast<std::size_t>(d.info.height - 1 - y) * rowBytes;
        std::swap_ranges(first, first + rowBytes, last);
    }
    ++d.info.captures;
    return true;
}

bool LibrwDevice::endFrame(std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d = *impl_;
    if(d.projecting)return fail(error,"frame retirement during shadow projection");
    if (!d.updating) return fail(error, "endFrame requires an active frame");
    d.finishTiming();
    d.camera->endUpdate();
    d.updating = false;
    d.frameReady = true;
    return glSucceeded(error, "endFrame");
}

bool LibrwDevice::discardCompletedFrame(std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d=*impl_;
    if(d.projecting || d.updating || !d.frameReady)return fail(error,"discard requires a completed frame");
    d.frameReady=false;return true;
}
bool LibrwDevice::present(std::string& error) {
    if(!contextCurrent())return fail(error,"render device context is not current");
    auto& d = *impl_;
    if(d.projecting)return fail(error,"presentation during shadow projection");
    if (!d.frameReady || d.updating) return fail(error, "present requires a completed frame");
    if(!d.borrowedContext && !d.selectedTarget)d.camera->showRaster(0); // Host composes UI, then swaps.
    d.pollTiming();
    if (!glSucceeded(error, "present")) return false;
    d.frameReady = false;
    ++d.info.framesPresented;
    return true;
}
rw::World* LibrwDevice::world() const { return impl_->world; }
rw::Camera* LibrwDevice::camera() const { return impl_->camera; }
const DeviceInfo& LibrwDevice::info() const { return impl_->info; }

} // namespace pal4::graphics
