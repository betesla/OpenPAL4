#include "core/combat/combat_scene_frame_runtime.h"

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class F>
void Reject(F&& action) {
    bool rejected{};
    try { action(); }
    catch (const std::exception&) { rejected = true; }
    Check(rejected, "invalid combat frame binding was accepted");
}

struct FrameSource final : pal4::portable::ICombatSceneFrameWordSource {
    std::map<std::uint32_t, std::uint32_t> words{{0x5000u, 0xabcdu}};
    std::vector<std::string>& calls;
    explicit FrameSource(std::vector<std::string>& events) : calls(events) {}
    std::uint32_t ReadFrameWord(std::uint32_t token) override {
        calls.emplace_back("frame-read");
        const auto found = words.find(token);
        if (found == words.end()) throw std::out_of_range("foreign frame");
        return found->second;
    }
};

struct Arena final : pal4::portable::ICombatArenaFrameProcessor {
    std::vector<std::string>& calls;
    explicit Arena(std::vector<std::string>& events) : calls(events) {}
    std::uint32_t ManagerToken() const override { return 0x6000u; }
    void ProcessFrame(std::uint32_t manager, std::uint32_t frame) override {
        Check(manager == 0x6000u && frame == 0xabcdu,
              "arena processor received foreign arguments");
        calls.emplace_back("arena");
    }
};

struct Renderer final : pal4::ICombatSystemFrameRenderer {
    std::vector<std::string>& calls;
    explicit Renderer(std::vector<std::string>& events) : calls(events) {}
    void Render(std::uint32_t frame) override {
        Check(frame == 0x5000u, "renderer received the wrong frame token");
        calls.emplace_back("renderer");
    }
};

void InactiveDispatchOrder() {
    std::vector<std::string> calls;
    pal4::CombatSystemFrameState state{};
    state.inactive = 1u;
    FrameSource source(calls);
    Arena arena(calls);
    pal4::portable::CombatSceneFrameRuntime runtime(0x3000u, state, source, arena);
    Renderer renderer(calls);
    runtime.BindFrame(0x5000u);
    pal4::CombatSceneFrame::Render(0x5000u, runtime, renderer);
    Check(calls == std::vector<std::string>{"frame-read", "arena", "renderer"},
          "inactive scene must process arena before rendering Combat");
    runtime.ClearFrame();
    Reject([&] { (void)runtime.ReadWord(0x5000u); });
}

void ActiveAndZeroPhaseRules() {
    std::vector<std::string> calls;
    pal4::CombatSystemFrameState state{};
    FrameSource source(calls);
    Arena arena(calls);
    pal4::portable::CombatSceneFrameRuntime runtime(0x3000u, state, source, arena);
    Renderer renderer(calls);
    runtime.BindFrame(0x5000u);

    // Original 0x58af70 processes the arena while the system is inactive or
    // while active but before Combat phase +508 becomes nonzero.
    pal4::CombatSceneFrame::Render(0x5000u, runtime, renderer);
    Check(calls == std::vector<std::string>{"frame-read", "arena", "renderer"},
          "zero phase must process arena before Combat rendering");
    calls.clear();
    state.phase = 1u;
    pal4::CombatSceneFrame::Render(0x5000u, runtime, renderer);
    Check(calls == std::vector<std::string>{"renderer"},
          "active nonzero phase must skip arena processing");

    Reject([&] { runtime.BindFrame(0x3000u); });
    Reject([&] { runtime.BindFrame(0x5004u); });
    runtime.ClearFrame();
    runtime.BindFrame(0x5004u);
    state.phase = 0u;
    Reject([&] { pal4::CombatSceneFrame::Render(0x5004u, runtime, renderer); });
    Reject([&] { (void)runtime.IsCombatSystemInactive(0xdeadbeefu); });
    Reject([&] { runtime.ProcessArenaFrame(0xdeadbeefu, 0xabcdu); });
}
}  // namespace

int main() {
    try {
        InactiveDispatchOrder();
        ActiveAndZeroPhaseRules();
    } catch (...) {
        return 1;
    }
    return 0;
}
