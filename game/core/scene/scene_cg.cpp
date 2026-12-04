#include "core/scene/scene_cg.h"
#include "core/effects/screen_effect_dispatcher.h"
#include "core/effects/screen_effect_script.h"
#include "core/scripting/script_effect_callbacks.h"
#include "core/session/game_manager_render_passes.h"
#include "core/session/game_manager_reset.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kToken = 1;
constexpr std::int32_t kOldTvKey = 12;
}

struct SceneCg::Impl final : ScreenEffectRuntimeStub, IScreenEffectDispatchRuntime,
                            IScriptEffectRuntime, IGameManagerRenderPassRuntime,
                            IGameManagerResetRuntime {
    ReadResource read;
    ISceneCgBackend& backend;
    ScreenEffectState effect{};
    ScreenEffectDispatcherState dispatcher{};
    std::vector<std::uint8_t> source;
    std::vector<std::uint8_t> buffer;
    std::string diagnostic;
    std::size_t cursor{};
    bool file_open{}, allocated{}, backend_owned{}, draw_ok{}, passes{}, selected{}, pass_ended{};
    explicit Impl(ReadResource r, ISceneCgBackend& b) : read(std::move(r)), backend(b) {
        dispatcher.enabled = 1;
    }
    void Error(std::string_view s) { diagnostic.assign(s.substr(0, 256)); }
    static void Require(bool condition) { if (!condition) throw std::logic_error("invalid Scene CG operation"); }
    void CallHandler(std::uint32_t handler, std::uint32_t slot) override {
        Require(handler == kToken);
        if (slot == 0x10u) { (void)ScreenEffectControl::Disable(effect); return; }
        if (slot == 0x34u) { (void)ScreenEffectScript::CleanupSingleScript(effect, *this); return; }
        throw std::logic_error("unsupported Scene CG handler slot");
    }
    std::uint32_t FirstNode(std::uint32_t) override { throw std::logic_error("unsupported reset"); }
    std::uint32_t NodeObject(std::uint32_t) override { throw std::logic_error("unsupported reset"); }
    void InvokeShutdown(std::uint32_t, std::uint32_t) override { throw std::logic_error("unsupported reset"); }
    void DeleteObject(std::uint32_t, std::uint8_t) override { throw std::logic_error("unsupported reset"); }
    std::uint32_t RemoveNode(ScreenEffectDispatcherState&, std::uint32_t) override { throw std::logic_error("unsupported reset"); }
    void CleanupCamera(std::uint32_t) override { throw std::logic_error("unsupported reset"); }
    std::uint32_t DestroyCameraRecord(std::uint32_t) override { throw std::logic_error("unsupported reset"); }
    std::uint32_t EffectManager() override { return kToken; }
    std::uint32_t HandleScriptCallback(std::uint32_t manager, std::int32_t key) override {
        Require(manager == kToken);
        if (key != kOldTvKey) { Error("unsupported Scene CG effect"); return 0; }
        if (!effect.loaded && !ScreenEffectScript::LoadOldTV(effect, 0, 0, *this)) {
            if (diagnostic.empty()) Error("OldTV capability unavailable");
            return 0;
        }
        ScreenEffectDispatcher::HandleScript(dispatcher, key, *this);
        return dispatcher.active > 0;
    }
    std::uint32_t CleanupScriptCallback(std::uint32_t) override { throw std::logic_error("unsupported callback"); }
    std::uint32_t ReadWord(std::uint32_t) override { throw std::logic_error("unsupported callback"); }
    std::uint32_t EmptyStringAddress() override { throw std::logic_error("unsupported callback"); }
    std::uint32_t PlayerManager() override { throw std::logic_error("unsupported callback"); }
    std::uint32_t PlayerByIndex(std::uint32_t, std::int32_t) override { throw std::logic_error("unsupported callback"); }
    std::uint32_t NpcManager() override { throw std::logic_error("unsupported callback"); }
    std::uint32_t FindNpc(std::uint32_t, std::uint32_t) override { throw std::logic_error("unsupported callback"); }
    ScriptEffectHandle CreateAtCoordinates(std::uint32_t, std::uint32_t, const std::array<float, 3>&, std::uint32_t, std::uint32_t) override { throw std::logic_error("unsupported callback"); }
    ScriptEffectHandle CreateAtAddress(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override { throw std::logic_error("unsupported callback"); }
    std::uint32_t ResetHandle(ScriptEffectHandle&) override { throw std::logic_error("unsupported callback"); }
    void PrepareSearch(ScreenEffectDispatcherState&) override {}
    std::uint32_t SearchNode(const ScreenEffectDispatcherState&, std::int32_t key) override {
        return key == kOldTvKey ? kToken : 0;
    }
    std::int32_t NodeKey(std::uint32_t) override { return kOldTvKey; }
    std::uint32_t NodeHandler(std::uint32_t) override { return kToken; }
    bool TestHandler(std::uint32_t, std::uint32_t) override { return effect.loaded != 0; }
    void ActivateHandler(std::uint32_t) override { (void)ScreenEffectControl::Enable(effect); }
    void Reset(ScreenEffectState& s) override { s = {}; }
    bool CheckCapability(std::uint32_t version) override {
        return version == 0xffff0101u && backend.SupportsOldTv();
    }
    void ProcessPackageScript() override {}
    void CleanupScriptEnvironment(std::uint32_t&) override {}
    std::uint32_t OpenFile(std::string_view path, std::string_view mode) override {
        Require(!file_open && !allocated);
        source.clear();
        if (mode != "r" || !read || !read(path, source) || source.empty() ||
            source.size() > std::numeric_limits<std::uint32_t>::max()) {
            Error("OldTV resource unavailable"); return 0;
        }
        cursor = 0; file_open = true; return kToken;
    }
    void SeekFile(std::uint32_t file, std::uint32_t offset, std::uint32_t origin) override {
        Require(file_open && file == kToken && (origin == 0 || origin == 2));
        const std::size_t base = origin == 2 ? source.size() : 0;
        Require(offset <= source.size() - base); cursor = base + offset;
    }
    std::uint32_t FileSize(std::uint32_t file) override { Require(file_open && file == kToken); return static_cast<std::uint32_t>(source.size()); }
    std::uint32_t AllocateBuffer(std::uint32_t bytes) override { Require(file_open && !allocated && bytes > 0); buffer.assign(bytes, 0); allocated = true; return kToken; }
    void ReadFile(std::uint32_t target, std::uint32_t bytes, std::uint32_t count, std::uint32_t file) override {
        Require(file_open && file == kToken && allocated && target == kToken && count == 1 && bytes == buffer.size() && bytes <= source.size() - cursor);
        std::copy_n(source.begin() + cursor, bytes, buffer.begin()); cursor += bytes;
    }
    void CloseFile(std::uint32_t file) override { Require(file_open && file == kToken); file_open = false; source.clear(); cursor = 0; }
    std::uint32_t CurrentD3DDevice() override { return kToken; }
    std::uint32_t LoadScript(std::uint32_t, std::uint32_t, std::uint32_t bytes,
        std::uint32_t, std::uint32_t, std::uint32_t config, std::uint32_t,
        std::uint32_t& output, std::uint32_t& error) override {
        Require(allocated && !file_open && bytes == buffer.size() && config == 0x105u && !backend_owned);
        backend_owned = true;
        bool ok = false;
        try { ok = backend.LoadOldTv(buffer, config); }
        catch (...) { ReleaseOwned(); throw; }
        if (!ok) {
            ReleaseOwned(); error = kToken;
            Error("OldTV backend load failed"); return 1;
        }
        output = kToken; return 0;
    }
    std::string_view ErrorText(std::uint32_t, std::string_view) override { return diagnostic; }
    void ShowError(std::string_view, std::uint32_t) override {}
    void ReleaseEnvironmentOnLoadError(std::uint32_t) override {}
    void FreeBuffer(std::uint32_t token) override { Require(allocated && token == kToken); buffer.clear(); allocated = false; }
    void ReleaseOwned() noexcept {
        if (!backend_owned) return;
        backend_owned = false;
        try { backend.Release(); } catch (...) { try { Error("OldTV release failed"); } catch (...) {} }
    }
    std::uint32_t ReleaseScript(std::uint32_t) override {
        ReleaseOwned();
        return 0;
    }
    std::uint8_t ReadByte(std::uint32_t token) override { return token == kToken; }
    void SelectTechnique(std::uint32_t, std::string_view name) override {
        if (name != "techOldTV") throw std::logic_error("unsupported Scene CG technique");
    }
    void ExecuteTechnique(std::uint32_t script, std::uint32_t& input, std::uint32_t flags) override {
        Require(script == kToken && input == kToken && flags == 0 && !passes);
        passes = true; input = 1;
    }
    void BindTexture(std::uint32_t, std::string_view, std::uint32_t) override {
        throw std::logic_error("unsupported Scene CG texture binding");
    }
    void LoadTexture(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t&) override {
        throw std::logic_error("unsupported Scene CG texture load");
    }
    void ReleaseEffectResource(std::uint32_t) override {
        throw std::logic_error("unsupported Scene CG resource release");
    }
    std::uint32_t InvokeRenderSlot(std::uint32_t script, std::uint32_t slot) override {
        Require(script == kToken && passes);
        if (slot == 272) { Require(selected && !pass_ended); pass_ended = true; }
        else if (slot == 276) { Require(!selected && pass_ended); passes = false; pass_ended = false; }
        else throw std::logic_error("unsupported Scene CG render slot");
        return 0;
    }
    std::uint32_t InvokeParameterSlot(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("unsupported Scene CG parameter slot");
    }
    std::int32_t PassCount(std::uint32_t handler, std::uint32_t frame) override {
        Require(handler == kToken && frame == kToken);
        return static_cast<std::int32_t>(ScreenEffectScript::ApplyOldTV(effect, frame, *this));
    }
    void SelectPass(std::uint32_t handler, std::int32_t index) override { Require(handler == kToken && passes && !selected && index == 0); selected = true; }
    std::uint8_t RenderPass(std::uint32_t handler, std::uint32_t, const ScreenEffectDispatcherState&) override { Require(handler == kToken && selected); return 0; }
    void FinishPass(std::uint32_t handler) override { Require(handler == kToken && selected); (void)ScreenEffectControl::StopRendering(effect, *this); selected = false; }
    void EndPasses(std::uint32_t handler) override { Require(handler == kToken && passes && !selected); (void)ScreenEffectControl::Render(effect, *this); }
    GameRenderDimensions ScreenDimensions() override { const auto d = backend.Dimensions(); return {d.width, d.height}; }
    std::uint32_t FrameTexture(std::uint32_t frame) override { Require(frame == kToken && selected); return kToken; }
    void DrawQuad(std::uint32_t texture, float x, float y, float width, float height, std::int32_t color) override {
        const auto d = backend.Dimensions();
        Require(texture == kToken && selected && x == 0 && y == 0 && width == d.width && height == d.height && color == -1);
        draw_ok = backend.DrawOldTv();
    }
};

SceneCg::SceneCg(ReadResource read, ISceneCgBackend& backend)
    : impl_(std::make_unique<Impl>(std::move(read), backend)) {}
SceneCg::~SceneCg() { try { Close(); } catch (...) {} }
bool SceneCg::Play(std::int32_t index) {
    auto& p = *impl_;
    p.diagnostic.clear();
    try { return ScriptEffectCallbacks::PlayCallback(index, p) != 0; }
    catch (const std::exception& e) { p.file_open = false; p.allocated = false; p.source.clear(); p.buffer.clear(); p.ReleaseOwned(); p.effect = {}; p.Error(e.what()); return false; }
    catch (...) { p.file_open = false; p.allocated = false; p.source.clear(); p.buffer.clear(); p.ReleaseOwned(); p.effect = {}; p.Error("OldTV load failed"); return false; }
}
void SceneCg::Stop() {
    auto& p = *impl_;
    try { GameManagerReset::StopActive(p.dispatcher, p); }
    catch (...) {
        p.ReleaseOwned(); p.effect = {};
        p.dispatcher.active = 0; p.dispatcher.current_key = 0; p.dispatcher.current_handler = 0;
        p.Error("OldTV stop failed");
    }
}
bool SceneCg::Render() {
    auto& p = *impl_;
    if (!Active()) return true;
    try {
        const auto size = p.backend.Dimensions();
        if (size.width <= 0 || size.height <= 0 || !p.backend.CaptureWorld()) {
            p.Error("OldTV world capture failed"); return false;
        }
        p.draw_ok = false; p.dispatcher.frame_state = kToken;
        GameManagerRenderPasses::Render(p.dispatcher, 0, p);
    }
    catch (...) { p.passes = false; p.selected = false; p.pass_ended = false; p.Error("OldTV draw failed"); return false; }
    if (!p.draw_ok) p.Error("OldTV draw failed");
    return p.draw_ok;
}
void SceneCg::Close() {
    Stop();
    (void)ScreenEffectScript::CleanupSingleScript(impl_->effect, *impl_);
}
void SceneCg::Abandon() {
    const bool owned = std::exchange(impl_->backend_owned, false);
    impl_->effect = {}; impl_->passes = false; impl_->selected = false; impl_->pass_ended = false;
    impl_->dispatcher.active = 0; impl_->dispatcher.current_key = 0; impl_->dispatcher.current_handler = 0;
    if (owned) { try { impl_->backend.Abandon(); } catch (...) { impl_->Error("OldTV abandon failed"); } }
}
bool SceneCg::Active() const { return impl_->dispatcher.active > 0 && impl_->effect.enabled != 0; }
std::string_view SceneCg::Diagnostic() const { return impl_->diagnostic; }
}  // namespace pal4::portable
