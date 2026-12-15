#pragma once
#include <cstdint>
#include <string_view>

namespace pal4::portable {
// One chapter owner survives world changes and graphics retirement. Render is
// called after world/effects and before gameplay UI on the current target.
class IChapterCg {
public:
    virtual ~IChapterCg()=default;
    virtual void Play(std::int32_t script_index)=0;
    virtual void Stop()=0;
    virtual void SetFrameElapsed(double){}
    virtual void Render()=0;
    virtual void Reset()=0;
    virtual bool CanSuspendGraphics()const noexcept{return true;}
    virtual void SuspendGraphics()=0;
    virtual void AbandonGraphics() noexcept=0;
    virtual bool Active()const noexcept=0;
    virtual std::string_view Diagnostic()const noexcept=0;
};
}
