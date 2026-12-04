#include "render/librw/librw_device.h"
#include "core/scene/camera_projection.h"
#include <stdexcept>

namespace pal4::graphics {
std::array<float,2> LibrwDevice::projectCameraScreen(const std::array<float,3>& point) const {
    auto* camera=this->camera();
    if(!camera || !camera->frameBuffer || !camera->frustumCacheValid)
        throw std::logic_error("camera screen projection requires a synchronized actual camera and raster");
    class Runtime final:public ICameraScreenProjectionRuntime {
        rw::Camera& camera;const std::array<float,3>& point;
    public:
        Runtime(rw::Camera& c,const std::array<float,3>& p):camera(c),point(p){}
        std::uint32_t ColorRaster(std::uint32_t c)override{if(c!=1u)throw std::invalid_argument("foreign projection camera");return 2u;}
        std::pair<std::int32_t,std::int32_t> RasterSize(std::uint32_t r)override{if(r!=2u)throw std::invalid_argument("foreign projection raster");return {camera.frameBuffer->width,camera.frameBuffer->height};}
        std::array<float,3> CalculatePosition(std::uint32_t s,std::uint32_t c,std::uint32_t offset)override{
            if(s!=3u || c!=1u || offset!=0x20u)throw std::invalid_argument("foreign camera projection input");
            const rw::V3d input{point[0],point[1],point[2]};rw::V3d output;
            rw::V3d::transformPoints(&output,&input,1,&camera.viewMatrix);return {output.x,output.y,output.z};
        }
        float NearPlane(std::uint32_t)override{return camera.nearPlane;}
        float FarPlane(std::uint32_t)override{return camera.farPlane;}
        std::uint32_t CameraType(std::uint32_t)override{return static_cast<std::uint32_t>(camera.projection);}
        float ViewWindowX(std::uint32_t)override{return camera.viewWindow.x;}
    } runtime(*camera,point);
    CameraDataState state;state.At(0)=1u;std::array<float,2> output;
    return CameraProjection(runtime).Project(state,output,3u);
}
}
