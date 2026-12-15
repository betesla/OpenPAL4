#pragma once

#include "core/effects/effect_transform.h"
#include "core/scene/world.h"
#include <stdexcept>

namespace pal4::portable {

// The two original frame callbacks read only the rotated translation before
// writing it through their own position facet. Do not rotate the parent or
// replace the object's separate scale and orientation tracks.
template<class Interface>
class LocalRevolutionFrame : public Interface {
public:
    LocalRevolutionFrame(unsigned frame,Point3 position)
        :frame_(frame),local_(InstanceMatrix(position,Point3{})){}
    void TranslateMatrix(unsigned matrix,const Point3& v,unsigned mode) override {
        Combine(matrix,InstanceMatrix(v,Point3{}),mode);
    }
    void RotateMatrix(unsigned matrix,const Point3& axis,float angle,unsigned mode) override {
        Combine(matrix,InstanceMatrix({},{axis[0]*angle,axis[1]*angle,axis[2]*angle}),mode);
    }
    void UpdateFrameObjects(unsigned frame) override {
        if(frame!=frame_)throw std::logic_error("foreign revolution frame");
        ValidateEffectMatrix(local_);
    }
    float ReadFloat(unsigned address) override {
        const auto offset=address-(frame_+64);
        if(offset>8 || offset%4)throw std::logic_error("invalid revolution component");
        return local_[12+offset/4];
    }
private:
    void Combine(unsigned matrix,const EffectMatrix& op,unsigned mode){
        if(matrix!=frame_+16 || mode!=2)throw std::logic_error("invalid revolution matrix");
        local_=MultiplyEffectMatrices(op,local_);
    }
    unsigned frame_;
    EffectMatrix local_;
};

} // namespace pal4::portable
