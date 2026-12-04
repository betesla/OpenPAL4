#pragma once
#include "core/characters/actor_runtime_state.h"
// Internal header: include after rw.h (upstream rw.h is not include-guarded).
#include <bit>
#include <cmath>
#include <stdexcept>

namespace pal4::graphics::actor_state {
inline void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
inline float Float(std::uint32_t word){
    const auto value=std::bit_cast<float>(word);
    Require(std::isfinite(value),"actor checkpoint: nonfinite numeric state");return value;
}
inline portable::ActorMatrixState Capture(const rw::Matrix& matrix){
    const std::array<float,12> values{matrix.right.x,matrix.right.y,matrix.right.z,
        matrix.up.x,matrix.up.y,matrix.up.z,matrix.at.x,matrix.at.y,matrix.at.z,
        matrix.pos.x,matrix.pos.y,matrix.pos.z};
    portable::ActorMatrixState out;out.flags=matrix.flags;
    for(unsigned i=0;i<values.size();++i){Require(std::isfinite(values[i]),"actor checkpoint: nonfinite matrix");out.components[i]=std::bit_cast<std::uint32_t>(values[i]);}
    return out;
}
inline rw::Matrix Restore(const portable::ActorMatrixState& value){
    rw::Matrix out{};const auto& w=value.components;
    out.right={Float(w[0]),Float(w[1]),Float(w[2])};out.up={Float(w[3]),Float(w[4]),Float(w[5])};
    out.at={Float(w[6]),Float(w[7]),Float(w[8])};out.pos={Float(w[9]),Float(w[10]),Float(w[11])};
    out.flags=value.flags;return out;
}
inline portable::ActorFrameState Capture(const rw::Frame& frame){return {Capture(frame.matrix),Capture(frame.ltm),frame.object.flags,frame.object.privateFlags};}
inline void Validate(const portable::ActorFrameState& value,bool root){
    (void)Restore(value.modelling);(void)Restore(value.ltm);
    Require(root || !(value.private_flags&rw::Frame::HIERARCHYSYNC),"actor checkpoint: non-root has hierarchy dirty flags");
}
inline void Restore(rw::Frame& frame,const portable::ActorFrameState& value){
    frame.matrix=Restore(value.modelling);frame.ltm=Restore(value.ltm);
    frame.object.flags=value.flags;frame.object.privateFlags=value.private_flags;
}
inline std::array<std::uint32_t,4> Capture(const rw::Sphere& sphere){
    return {std::bit_cast<std::uint32_t>(sphere.center.x),std::bit_cast<std::uint32_t>(sphere.center.y),
        std::bit_cast<std::uint32_t>(sphere.center.z),std::bit_cast<std::uint32_t>(sphere.radius)};
}
inline rw::Sphere Sphere(const std::array<std::uint32_t,4>& words){
    rw::Sphere out{{Float(words[0]),Float(words[1]),Float(words[2])},Float(words[3])};
    Require(out.radius>=0,"actor checkpoint: negative sphere radius");return out;
}
}
