#include "core/scene/world_frame_context.h"
#include "core/objects/game_camera.h"

#include <stdexcept>

namespace {
using namespace pal4;
using namespace pal4::portable;
void Check(bool value) { if (!value) throw std::runtime_error("world frame contract"); }
template<class F> void Reject(F f) {
    bool rejected = false;
    try { f(); } catch (const std::exception&) { rejected = true; }
    Check(rejected);
}
struct Runtime final : IChapterWorldFrameRuntime {
    const GameCameraSystem& owner;
    ChapterWorldFrameContext* context{};
    bool fail{}, nested_rejected{};
    unsigned calls{};
    explicit Runtime(const GameCameraSystem& value) : owner(value) {}
    void ValidateFrameOwners(std::uint32_t arena, std::uint32_t camera,
                             const GameCameraSystem& actual) const override {
        if (arena != 5 || camera != 7 || &actual != &owner)
            throw std::logic_error("foreign owners");
    }
    void ProcessFrame(std::uint32_t arena, std::uint32_t camera) override {
        Check(arena == 5 && camera == 7);
        try { context->ProcessFrame(arena, camera); }
        catch (const std::logic_error&) { nested_rejected = true; }
        ++calls;
        if (fail) throw std::runtime_error("frame failure");
    }
    std::uint32_t ReadWord(std::uint32_t) override { throw std::logic_error("unexpected"); }
    std::uint8_t ReadByte(std::uint32_t) override { throw std::logic_error("unexpected"); }
    std::uint32_t Call(GameWorldFrameOperation, std::uint32_t, std::uint32_t) override {
        throw std::logic_error("unexpected");
    }
};
}
int main() {
    try {
        GameCameraSystem camera;
        GameCameraSystem foreign;
        Runtime runtime(camera);
        ChapterWorldFrameContext context(5, runtime);
        runtime.context = &context;
        Reject([&] { (void)context.ReadFrameWord(30); });
        Reject([&] { context.Begin(30, 7, foreign); });
        context.Begin(30, 7, camera);
        Check(context.ReadFrameWord(30) == 7 && context.ManagerToken() == 5);
        Reject([&] { context.Begin(31, 7, camera); });
        Reject([&] { context.ProcessFrame(5, 8); });
        runtime.fail = true;
        Reject([&] { context.ProcessFrame(5, 7); });
        runtime.fail = false;
        context.ProcessFrame(5, 7);
        Check(runtime.calls == 2 && runtime.nested_rejected);
        context.End();
        Reject([&] { (void)context.ReadFrameWord(30); });
        return 0;
    } catch (...) { return 1; }
}
