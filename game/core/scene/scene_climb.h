#pragma once
#include "core/scene/world.h"
#include "core/resources/binary_xml_config.h"
namespace pal4::portable {
class ISceneClimbMotion {
public:
    virtual ~ISceneClimbMotion()=default;
    virtual void BeginClimb(Point3 near_end,Point3 far_end,float heading,std::uint32_t side)=0;
};
bool BeginSceneClimb(const pal4::BinaryXmlConfig&,Point3 object_rotation,Point3 actor,ISceneClimbMotion&);
}
