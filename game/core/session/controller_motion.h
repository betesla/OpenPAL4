#pragma once
#include "core/scene/scene_climb.h"
#include <cstdint>

namespace pal4::portable {
struct ChapterHost;
class IChapterControllerMotionMath {
public:
    virtual ~IChapterControllerMotionMath()=default;
    virtual void NormalizeRwVector(Point3& vector)=0;
};
// Borrows the scene and controller owners. The host advances PlayerWalks once
// per world frame, then advances the selected controller subobject once.
class ChapterControllerMotion final:public ISceneClimbMotion {
public:
    ChapterControllerMotion(ChapterHost&,IChapterControllerMotionMath&);
    void BeginClimb(Point3 near_end,Point3 far_end,float heading,std::uint32_t side) override;
    bool Advance(float elapsed);
private:
    struct Runtime;
    ChapterHost& host_;
    IChapterControllerMotionMath& math_;
};
}
