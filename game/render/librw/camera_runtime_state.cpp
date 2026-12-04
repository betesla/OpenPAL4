#include "camera_runtime_state.h"
#include <rw.h>
#include "actor_state_codec.h"
#include <cstring>

namespace pal4::graphics {
// The private device fields (pose/target/ambient) live in device.cpp. Camera
// numeric encoding is kept separate from platform/context composition.
namespace camera_state {
using State=portable::RenderCameraNumericState;
using actor_state::Capture;using actor_state::Float;
static std::uint32_t Word(float value){(void)Float(std::bit_cast<std::uint32_t>(value));return std::bit_cast<std::uint32_t>(value);}
State CaptureNumeric(const rw::Camera& camera){
    State s;s.frame=Capture(*camera.getFrame());s.flags=camera.object.object.flags;s.private_flags=camera.object.object.privateFlags;
    s.view_window={Word(camera.viewWindow.x),Word(camera.viewWindow.y)};s.view_offset={Word(camera.viewOffset.x),Word(camera.viewOffset.y)};
    s.near_far_fog={Word(camera.nearPlane),Word(camera.farPlane),Word(camera.fogPlane)};s.projection=camera.projection;
    if(camera.depthMappingValid)s.z_scale_shift=std::array{Word(camera.zScale),Word(camera.zShift)};
    if(camera.frustumCacheValid){
        auto& c=s.cache.emplace();c.view=Capture(camera.viewMatrix);
        for(unsigned i=0;i<6;++i){const auto& p=camera.frustumPlanes[i];c.planes[i]={Word(p.plane.normal.x),Word(p.plane.normal.y),Word(p.plane.normal.z),Word(p.plane.distance)};c.closest[i]={p.closestX,p.closestY,p.closestZ};}
        for(unsigned i=0;i<8;++i){const auto& p=camera.frustumCorners[i];c.corners[i]={Word(p.x),Word(p.y),Word(p.z)};}
        const auto& b=camera.frustumBoundBox;c.bounds={Word(b.sup.x),Word(b.sup.y),Word(b.sup.z),Word(b.inf.x),Word(b.inf.y),Word(b.inf.z)};
    }
    if(camera.deviceMatricesValid){
        auto& words=s.device_matrices.emplace();static_assert(sizeof(camera.devView)==16*sizeof(std::uint32_t));
        std::memcpy(words.data(),&camera.devView,sizeof(camera.devView));std::memcpy(words.data()+16,&camera.devProj,sizeof(camera.devProj));
    }
    return s;
}
void ValidateFog(const portable::RenderFogRuntimeState& s){
    using actor_state::Require;
    const auto mode=static_cast<int>(s.mode);
    Require(mode>=static_cast<int>(portable::RenderFogMode::legacy_vertex)&&mode<=static_cast<int>(portable::RenderFogMode::linear),"camera checkpoint: invalid fragment fog mode");
    for(auto word:s.parameters)(void)Float(word);
    const auto& fog=s.parameters;
    Require(Float(fog[2])>=0&&Float(fog[3])>=0&&Float(fog[3])<=1,"camera checkpoint: invalid fragment fog density/factor");
    Require(s.mode!=portable::RenderFogMode::linear||Float(fog[0])!=Float(fog[1]),"camera checkpoint: degenerate fragment fog range");
}
void ValidateNumeric(const State& s){
    using actor_state::Require;actor_state::Validate(s.frame,true);
    for(auto band:{s.view_window,s.view_offset})for(auto word:band)(void)Float(word);
    if(s.z_scale_shift)for(auto word:*s.z_scale_shift)(void)Float(word);
    for(auto word:s.near_far_fog)(void)Float(word);
    Require(s.projection==rw::Camera::PERSPECTIVE||s.projection==rw::Camera::PARALLEL,"camera checkpoint: invalid projection");
    Require(Float(s.near_far_fog[0])>0&&Float(s.near_far_fog[1])>Float(s.near_far_fog[0])&&Float(s.view_window[0])>0&&Float(s.view_window[1])>0,"camera checkpoint: invalid clip/view limits");
    Require(s.cache.has_value()||(s.frame.private_flags&rw::Frame::HIERARCHYSYNCOBJ),"camera checkpoint: uninitialized frustum without pending object sync");
    if(s.cache){const auto& c=*s.cache;(void)actor_state::Restore(c.view);
        for(const auto& p:c.planes)for(auto word:p)(void)Float(word);
        for(const auto& p:c.corners)for(auto word:p)(void)Float(word);
        for(auto word:c.bounds)(void)Float(word);
        for(const auto& p:c.closest)for(auto bit:p)Require(bit<=1,"camera checkpoint: invalid closest corner");
    }
    if(s.device_matrices)for(auto word:*s.device_matrices)(void)Float(word);
}
void ValidateComposition(const portable::RenderCameraRuntimeState& s){
    using actor_state::Require;
    ValidateFog(s.fog);
    if(s.ambient)for(auto word:*s.ambient)Require(Float(word)>=0,"camera checkpoint: negative ambient light");
    const auto& p=s.pose;
    for(auto v:{p.eye,p.right,p.up,p.at})for(float value:v)Require(std::isfinite(value),"camera checkpoint: invalid CPU pose");
    for(float value:{p.nearPlane,p.farPlane,p.viewWindow[0],p.viewWindow[1]})Require(std::isfinite(value),"camera checkpoint: invalid CPU pose limits");
    Require(p.projection==portable::RenderProjection::perspective||p.projection==portable::RenderProjection::parallel,"camera checkpoint: invalid CPU projection");
    Require(p.nearPlane>0&&p.farPlane>p.nearPlane&&p.viewWindow[0]>0&&p.viewWindow[1]>0,"camera checkpoint: invalid CPU pose limits");
}
void ApplyNumeric(rw::Camera& camera,const State& s)noexcept{
    // Validation has completed for the entire scene. No getter, transform,
    // synchronization, library setter or callback runs during publication.
    const auto f=[](auto word){return std::bit_cast<float>(word);};
    actor_state::Restore(*camera.getFrame(),s.frame);camera.object.object.flags=s.flags;camera.object.object.privateFlags=s.private_flags;
    camera.viewWindow={f(s.view_window[0]),f(s.view_window[1])};camera.viewOffset={f(s.view_offset[0]),f(s.view_offset[1])};
    camera.nearPlane=f(s.near_far_fog[0]);camera.farPlane=f(s.near_far_fog[1]);camera.fogPlane=f(s.near_far_fog[2]);camera.projection=s.projection;
    camera.depthMappingValid=s.z_scale_shift.has_value();
    if(s.z_scale_shift){camera.zScale=f((*s.z_scale_shift)[0]);camera.zShift=f((*s.z_scale_shift)[1]);}
    camera.frustumCacheValid=s.cache.has_value();camera.deviceMatricesValid=s.device_matrices.has_value();
    if(s.cache){const auto& c=*s.cache;camera.viewMatrix=actor_state::Restore(c.view);
        for(unsigned i=0;i<6;++i){auto& p=camera.frustumPlanes[i];const auto& w=c.planes[i];p.plane={{f(w[0]),f(w[1]),f(w[2])},f(w[3])};p.closestX=c.closest[i][0];p.closestY=c.closest[i][1];p.closestZ=c.closest[i][2];}
        for(unsigned i=0;i<8;++i){const auto& w=c.corners[i];camera.frustumCorners[i]={f(w[0]),f(w[1]),f(w[2])};}
        const auto& w=c.bounds;camera.frustumBoundBox.sup={f(w[0]),f(w[1]),f(w[2])};camera.frustumBoundBox.inf={f(w[3]),f(w[4]),f(w[5])};
    }
    if(s.device_matrices){std::memcpy(&camera.devView,s.device_matrices->data(),sizeof(camera.devView));std::memcpy(&camera.devProj,s.device_matrices->data()+16,sizeof(camera.devProj));}
}
}
}
