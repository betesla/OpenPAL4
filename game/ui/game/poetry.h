#pragma once
#include "core/scripting/script_stack.h"
#include <functional>
#include <memory>

namespace pal4::portable {
// The presentation loads the original PoetryWindow<index> layout and exposes
// its 28 No01..No28 children. ScheduleReset must use the game's UI timer queue.
class IPoetryPresentation {
public:
    virtual ~IPoetryPresentation() = default;
    virtual void Open(std::uint32_t index) = 0;
    virtual void Close() = 0;
    virtual void SetVisible(bool visible) = 0;
    virtual bool Visible() const = 0;
    virtual void SetEnabled(bool enabled) = 0;
    virtual void SetAlpha(std::uint32_t index, float alpha) = 0;
    virtual float Alpha(std::uint32_t index) const = 0;
    virtual void ScheduleReset(float delay, std::function<void()> callback) = 0;
    virtual void CancelReset() = 0;
};

class PoetryServices final : public IScriptContextServices {
public:
    PoetryServices(IScriptContextServices& next, IPoetryPresentation& presentation);
    ~PoetryServices();
    void OnCall(const ScriptRequest&) override;
    ScriptResponse Invoke(const ScriptRequest&) override;
    // Called once in the original UI-frame update position, then complete the
    // returned token on the owning ScriptStack outside its Tick.
    std::optional<ScriptToken> Advance(double elapsed);
    void Cancel();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
