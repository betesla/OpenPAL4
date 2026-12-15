#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace pal4::portable {class ChapterCombatSystemOwner;class ControlPageView;struct ControlPointerEvent;}

namespace pal4::sdl_game {
struct RmlCombatEndingInputServices {
    std::function<std::uint32_t()> resultStep;
    std::function<void()> showResult,hideResult;
    std::function<void(std::uint32_t)> writeResult;
};

// Shares the original result input dispatcher. Leaving Combat is deferred
// until the owning simulation has unwound the input and battle-task stacks.
class RmlCombatEndingInput final {
public:
    RmlCombatEndingInput(portable::ControlPageView&,portable::ChapterCombatSystemOwner&,
                         RmlCombatEndingInputServices);
    ~RmlCombatEndingInput();
    RmlCombatEndingInput(const RmlCombatEndingInput&)=delete;
    RmlCombatEndingInput& operator=(const RmlCombatEndingInput&)=delete;
    void SetResult(std::uint32_t);
    bool Key(std::uint32_t);
    bool Pointer(const portable::ControlPointerEvent&);
    void RequestEnd(std::uint32_t);
    std::optional<std::uint32_t> TakeEndRequest();
    void Close();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
