#pragma once
#include "core/effects/effect_playback.h"
namespace pal4::portable {
// Borrows a scene's playback owner; release this before clearing that owner.
// Actor indices are portable IDs, never truncated host pointers.
class ControllerFlash {
public:
    explicit ControllerFlash(EffectPlayback&);
    ~ControllerFlash();
    ControllerFlash(const ControllerFlash&)=delete;
    ControllerFlash& operator=(const ControllerFlash&)=delete;
    void Update(std::uint32_t actor,std::uint32_t mode,const EffectMatrix& parent);
    void RefreshParent(const std::function<EffectMatrix(std::uint32_t)>&);
    bool Active() const;
    void Stop();
    void Clear();
    EffectPlayback::Handle Handle() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
