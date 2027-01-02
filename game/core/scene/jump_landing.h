#pragma once
#include "core/scene/scene_movement.h"
#include <optional>

namespace pal4::portable {

// Only the static floor accepted at takeoff is a stable landing reference.
// Never reuse a preview from a previous charge or a moving platform.
class JumpLandingGuard {
public:
    void Begin(const SceneMovement& floor,Point3 finish,bool accepted){
        target_.reset();
        if(!accepted || floor.ActiveChild()!=0)return;
        // The barycentric hit may differ by a few ulps in XZ. Keep the
        // requested XZ so that stopping there is stable on the next frame.
        if(const auto hit=floor.LastHit()){
            finish[1]=hit->position[1];
            target_=finish;
        }
    }

    void Constrain(SceneMovement& floor,const Point3& position,float radius,
                   const Point3& requested,Point3& resolved){
        if(!target_)return;
        const auto& goal=*target_;
        const bool deflected=resolved[0]!=requested[0] || resolved[2]!=requested[2];
        const float dx=goal[0]-position[0],dz=goal[2]-position[2];
        const float distance2=dx*dx+dz*dz;
        const float step2=requested[0]*requested[0]+requested[2]*requested[2];
        // On M03/1 a step can overshoot the edge just before touchdown.
        // Re-enabling the walls can then push the player further into space.
        // Only shorten that last step, or roll back at most one step along
        // the flight. A wall encountered before the target must still win.
        const bool belowGoal=requested[1]<0.f && position[1]<goal[1];
        if(floor.ActiveChild()!=0 || (belowGoal && !deflected) ||
           (deflected && dx*requested[0]+dz*requested[2]>0.f)){
            target_.reset();
            return;
        }
        if(requested[1]<0.f && distance2<=step2 && distance2<=radius*radius){
            const Point3 next{position[0]+resolved[0],position[1]+requested[1],position[2]+resolved[2]};
            if(!floor.ProbeFloor({next[0],position[1],next[2]},0.f,2000.f) &&
               !floor.SweepFloor(position,next)){
                if(!belowGoal){
                    resolved[0]=dx;
                    resolved[2]=dz;
                    return;
                }
                // The previous step can pass the goal on a descending
                // slope. Never pull the player back uphill. Cancel the wall
                // push only if this very step lands directly underfoot.
                if(floor.SweepFloor(position,{position[0],next[1],position[2]})){
                    resolved[0]=0.f;
                    resolved[2]=0.f;
                }
            }
        }
        if(deflected)target_.reset();
    }
private:
    std::optional<Point3> target_;
};

} // namespace pal4::portable
