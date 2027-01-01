// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#pragma once
#include "tread_gait.h"

namespace pal4::locomotor {

// One instance per animated character, never shared across clumps.
struct Feet {
    float pelvisShift{}, contact[2]{}, residual[2]{}, lock[2]{}, tilt[2]{};
    float stepLift[2]{}, sway{};

    bool onTreads() const { return treads.enabled(); }
    void apply(Matrix* pose, const Rig& rig, Vec root, Vec forward, float dt, float speed, float turnRate,
               float weight, bool moving, const Ground& ground, bool walking = false);

  private:
    TreadGait treads{};
    bool placeTreads(Matrix* pose, const Rig& rig, Vec root, Vec forward, Vec right, float dt,
                     float weight, bool walking, const Ground& ground);
    struct Track {
        Vec anchor{}, heading{}, previous{}, pole{}, normal{}, pivotAnchor{};
        float floor{}, pivotRelease{};
        Vec lastSole{};
        float kneeAngle{};
        bool kneeReady{};
        bool sampled{}, planted{}, releasing{}, pivotSupport{};
        float hold(Vec mid, Vec direction, float len, float stance, float steady, float travel);
    } track[2]{};
    float pivotStep(float turnRate, float dt, bool moving);
    Vec lastRoot{}, lastForward{};
    float stairTime{}, turnPhase{}, turnBlend{}, firstSide{};
    bool active{};
};

} // namespace pal4::locomotor
