#pragma once
#include "motion.h"

namespace pal4::locomotor {
// Capture corrections in anatomical space before the solver. Dependencies
// are validated when mounting: each target has a single, non-target owner.
struct Attachments {
    Matrix offsets[capacity]{};
    void capture(const Rig& rig,const Matrix* pose){
        int i=0;
        for(auto& link:rig.links)offsets[i++]=relative(pose[link.owner],pose[link.slot]);
    }
    void restore(const Rig& rig,Matrix* pose,bool onTreads){
        int i=0;
        for(auto& link:rig.links){
            auto& m=pose[link.slot];
            m=compose(pose[link.owner],onTreads && link.onStep?link.rest:offsets[i]);
            m.flags&=~0x20000u;
            ++i;
        }
    }
};
}
