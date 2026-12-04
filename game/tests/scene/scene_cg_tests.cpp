#include "core/scene/scene_cg.h"
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

using namespace pal4::portable;
static void Check(bool value) { if (!value) std::abort(); }
struct Backend final : ISceneCgBackend {
    std::vector<std::string> calls;
    std::vector<std::uint8_t> loaded;
    bool load_ok = true, capture_ok = true, draw_ok = true, supported = true, throw_load = false, throw_release = false;
    bool SupportsOldTv() const override { return supported; }
    SceneCgDimensions Dimensions() const override { return {800, 600}; }
    bool LoadOldTv(std::span<const std::uint8_t> bytes, std::uint32_t config) override {
        Check(config == 0x105); calls.push_back("load"); loaded.assign(bytes.begin(), bytes.end());
        if (throw_load) throw std::runtime_error("shader compile failed");
        return load_ok;
    }
    bool CaptureWorld() override { calls.push_back("capture"); return capture_ok; }
    bool DrawOldTv() override { calls.push_back("draw"); return draw_ok; }
    void Release() override { calls.push_back("release"); if (throw_release) throw 1; }
    void Abandon() override { calls.push_back("abandon"); }
};
int main(int argc, char** argv) {
    std::vector<std::uint8_t> bytes = {'f', 'x'};
    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        Check(static_cast<bool>(file)); bytes.assign(std::istreambuf_iterator<char>(file), {}); Check(!bytes.empty());
    }
    Backend backend;
    bool available = true;
    int reads = 0;
    SceneCg cg([&](std::string_view path, std::vector<std::uint8_t>& out) {
        Check(path == "gamedata\\2D\\ScreenEffect\\OldTVScreen\\OldTV.fx");
        ++reads; if (!available) return false; out = bytes; return true;
    }, backend);
    Check(!cg.Play(10)); Check(!cg.Active()); Check(backend.calls.empty());
    available = false; Check(!cg.Play(11)); Check(backend.calls.empty()); available = true;
    backend.load_ok = false; Check(!cg.Play(11));
    Check((backend.calls == std::vector<std::string>{"load", "release"}));
    backend.calls.clear(); backend.throw_load = true; Check(!cg.Play(11));
    Check((backend.calls == std::vector<std::string>{"load", "release"}));
    Check(cg.Diagnostic() == "shader compile failed");
    backend.throw_load = false;
    backend.calls.clear(); backend.load_ok = true;
    Check(cg.Play(11)); Check(backend.loaded == bytes); Check(cg.Active());
    Check(cg.Render()); cg.Stop(); Check(!cg.Active()); Check(cg.Render());
    const int reads_before_replay = reads;
    Check(cg.Play(11)); Check(reads == reads_before_replay + 1); Check(cg.Render());
    Check((backend.calls == std::vector<std::string>{"load", "capture", "draw", "release", "load", "capture", "draw"}));
    backend.capture_ok = false; Check(!cg.Render()); Check(!cg.Diagnostic().empty());
    cg.Close(); Check(backend.calls.back() == "release");
    backend.capture_ok = true; Check(cg.Play(11)); cg.Abandon(); Check(backend.calls.back() == "abandon");
    cg.Close(); Check(backend.calls.back() == "abandon");
    Check(cg.Play(11)); backend.throw_release = true; cg.Stop(); Check(!cg.Active());
    backend.throw_release = false; Check(cg.Play(11)); cg.Close(); cg.Close();
}
