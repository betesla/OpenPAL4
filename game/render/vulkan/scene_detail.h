#pragma once
#include "native_dff_frustum.h"

namespace pal4::vulkan {
// Optional detail budget for dense, masked scenery layers. World-space distance
// avoids popping while rotating the camera. Keep large silhouettes longer.
inline bool DistantDetail(const DffWorldBox& box,const DffMatrix& transform,
                          const std::array<double,3>& eye,bool alreadyHidden=false){
    if(!box.valid)return false;
    double distance2=0,radius2=0;
    for(int i=0;i<3;++i){
        const double delta=box.world[i]-eye[i];
        distance2+=delta*delta;
        double half=0;
        for(int j=0;j<3;++j)half+=std::abs(transform[j][i])*box.extent[j];
        radius2+=half*half;
    }
    if(!std::isfinite(distance2) || !std::isfinite(radius2) || radius2>400.*400.)return false;
    const double range=(alreadyHidden?1220.:1300.)+6.*std::sqrt(radius2);
    return distance2>range*range;
}
}
