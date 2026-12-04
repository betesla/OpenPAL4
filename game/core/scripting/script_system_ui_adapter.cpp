#include "core/scripting/script_system_ui_adapter.h"
#include "core/scripting/script_system_ui.h"
#include <stdexcept>

namespace pal4::portable {
namespace {
class OpenRuntime final : public IScriptSystemUiRuntime {
public:
    explicit OpenRuntime(IScriptSystemUiOwner& owner) : owner_(owner) {}
    std::uint32_t Game() override { return kGame; }
    void InitializeStateAndUi(std::uint32_t game, std::uint32_t state,
                              std::uint32_t flags) override {
        if (game != kGame) throw std::logic_error("invalid System game owner");
        owner_.EnterSystem(state, flags);
    }
    std::uint32_t UiFrameManager() override { return kFrames; }
    void ProcessEvent(std::uint32_t tree, std::uint32_t descriptor,
                      std::uint32_t selector, std::uint32_t reserved) override {
        if (tree != kFrames + 0x104u)
            throw std::logic_error("invalid System event owner");
        owner_.DispatchSystemEvent(descriptor, selector, reserved);
    }
    void SetGameDataEntry(std::uint32_t, std::uint32_t, std::uint8_t) override {
        throw std::logic_error("System permission is not an open operation");
    }
    void SetFrameFlag(std::uint32_t, std::uint8_t) override {
        throw std::logic_error("System frame flag is not an open operation");
    }
private:
    static constexpr std::uint32_t kGame = 1u, kFrames = 2u;
    IScriptSystemUiOwner& owner_;
};
}
void ScriptSystemUiAdapter::Open(std::int32_t index) {
    OpenRuntime runtime(owner_);
    ScriptSystemUi::Open(static_cast<std::uint32_t>(index), runtime);
}
}
