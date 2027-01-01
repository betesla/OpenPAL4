// Portable biped kinematics adapted from Motion 0.1.4 by 北风7P.
// Calibrations, asset matching and tuning belong to the signed resource.
#pragma once
#include "feet.h"

namespace pal4::locomotor {
struct Options {
    float blendTime{.18f}, turnTime{.14f}, body{1}, ik{1};
    float start=.85f, change=.75f, stop=1.15f;
};
Matrix compose(const Matrix& parent, Matrix child);
Matrix relative(const Matrix& parent, Matrix child);
bool rigid(const Matrix& m);

// One track per player slot. Every frame starts from the untouched native
// animation, never from last frame's IK or from a borrowed RW pointer.
class Motion {
  public:
    Feet feet{};
    float speed{}, turnRate{}, yawOffset{}, blend{}, twist{}, lean{}, bank{};
    Vec facing{};
    bool pivoting() const { return action == pivotAction; }
    void reset() {
        action = 0;
        haveRest = false;
    }
    bool process(Matrix* modelPose, const Rig& rig, const Matrix& root, int clip, float dt,
                 const Options& options, const Ground& ground);

  private:
    void blendPose(Matrix* m, const Rig& rig, float dt, float duration, bool changed);
    static constexpr int pivotAction = 4; // internal state, not an imported clip
    Matrix history[capacity]{}, source[capacity]{}, rest[capacity]{};
    bool haveRest{};
    Vec lastRoot{}, lastDirection{};
    int action{};
    float age{}, blendDuration{};
};
} // namespace pal4::locomotor
