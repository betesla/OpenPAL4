#include "core/scene/scene_cg.h"
#include "core/effects/screen_effect_dispatcher.h"
#include "core/effects/screen_effect_script.h"
#include "core/scripting/script_effect_callbacks.h"
#include "core/session/game_manager_render_passes.h"
#include "core/session/game_manager_reset.h"
#include "core/tasks/timed_effect_state.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kToken = 1;
constexpr std::int32_t kOldTvKey = 12;
constexpr std::int32_t kInvertKey = 2;
constexpr std::int32_t kBlurKey = 10;
constexpr std::int32_t kTimedScriptIndex = 5;

// The shared original clock rotates record identities. The portable adapter
// stores those identities as backend texture slots rather than native pointers.
class TimedSceneCapture final : public ITimedEffectMemory {
    static constexpr std::uint32_t kSlots = 4;
    static constexpr std::uint32_t kCapture = 0x100;
    TimedEffectState state_{};
    std::array<std::uint32_t,kTimedEffectHistoryCount> history_{};
    std::uint32_t capture_{};
    bool captured_{};

    std::uint32_t Read32(std::uint32_t address) override {
        return address==kCapture+16 ? capture_ : history_.at((address-kSlots)/4);
    }
    void Write32(std::uint32_t address,std::uint32_t value) override {
        if(address==kCapture+16)capture_=value;
        else history_.at((address-kSlots)/4)=value;
    }
public:
    bool Active() const { return state_.enabled!=0; }
    void Start() {
        state_={};
        state_.loaded=1;
        state_.camera_count=kTimedEffectHistoryCount;
        state_.cameras_begin=kSlots;
        state_.interval=kTimedEffectInterval;
        std::iota(history_.begin(),history_.end(),0u);
        capture_=kTimedEffectHistoryCount;
        captured_=false;
        (void)TimedEffectControl::Start(state_);
    }
    void SetElapsed(double elapsed) {
        if(!std::isfinite(elapsed) || elapsed<0)throw std::invalid_argument("invalid timed Scene CG frame time");
        (void)TimedEffectManager::SetDelta(state_,elapsed);
    }
    bool Render(ISceneCgBackend& backend) {
        if(captured_)(void)TimedEffectControl::Advance(state_,kCapture,*this);
        if(!backend.CaptureTimed(capture_))return false;
        captured_=true;
        for(std::uint32_t layer=0;layer<state_.completed_cycles;++layer) {
            const auto alpha=TimedEffectRenderer::LayerAlpha(state_.camera_count,layer);
            if(!backend.DrawTimed(history_[layer],alpha))return false;
        }
        return true;
    }
    void Stop() {
        (void)TimedEffectControl::Stop(state_,*this);
        state_={};
        captured_=false;
    }
};
}

struct SceneCg::Impl final : ScreenEffectRuntimeStub, IScreenEffectDispatchRuntime,
                            IScriptEffectRuntime, IGameManagerRenderPassRuntime,
                            IGameManagerResetRuntime {
    ReadResource read;
    ISceneCgBackend& backend;
    ScreenEffectState effect{};
    ScreenEffectDispatcherState dispatcher{};
    TimedSceneCapture timed;
    std::vector<std::uint8_t> source;
    std::vector<std::uint8_t> buffer;
    std::string diagnostic;
    std::size_t cursor{};
    std::int32_t shader_key{};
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
        if (key != kOldTvKey && key != kInvertKey && key != kBlurKey) { Error("unsupported Scene CG effect"); return 0; }
        shader_key = key;
        if (!effect.loaded) {
            const bool loaded=key==kInvertKey?ScreenEffectScript::LoadInvert(effect,0,0,*this)
                :key==kBlurKey?ScreenEffectScript::LoadBlur(effect,0,0,*this)
                              :ScreenEffectScript::LoadOldTV(effect,0,0,*this);
            if (!loaded) {
                if (diagnostic.empty()) Error(key==kInvertKey?"Invert capability unavailable":key==kBlurKey?"Blur capability unavailable":"OldTV capability unavailable");
                return 0;
            }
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
        return key == shader_key ? kToken : 0;
    }
    std::int32_t NodeKey(std::uint32_t) override { return shader_key; }
    std::uint32_t NodeHandler(std::uint32_t) override { return kToken; }
    bool TestHandler(std::uint32_t, std::uint32_t) override { return effect.loaded != 0; }
    void ActivateHandler(std::uint32_t) override { (void)ScreenEffectControl::Enable(effect); }
    void Reset(ScreenEffectState& s) override { s = {}; }
    bool CheckCapability(std::uint32_t version) override {
        if(shader_key==kBlurKey)return version==0xffff0200u && backend.SupportsBlur();
        return version == 0xffff0101u && (shader_key==kInvertKey?backend.SupportsInvert():backend.SupportsOldTv());
    }
    void ProcessPackageScript() override {}
    void CleanupScriptEnvironment(std::uint32_t&) override {}
    std::uint32_t OpenFile(std::string_view path, std::string_view mode) override {
        Require(!file_open && !allocated);
        source.clear();
        if (mode != "r" || !read || !read(path, source) || source.empty() ||
            source.size() > std::numeric_limits<std::uint32_t>::max()) {
            Error(shader_key==kInvertKey?"Invert resource unavailable":shader_key==kBlurKey?"Blur resource unavailable":"OldTV resource unavailable"); return 0;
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
        Require(allocated && !file_open && bytes == buffer.size() && config == (shader_key==kBlurKey?0x104u:0x105u) && !backend_owned);
        backend_owned = true;
        bool ok = false;
        try { ok = shader_key==kInvertKey?backend.LoadInvert(buffer,config):shader_key==kBlurKey?backend.LoadBlur(buffer,config):backend.LoadOldTv(buffer,config); }
        catch (...) { ReleaseOwned(); throw; }
        if (!ok) {
            ReleaseOwned(); error = kToken;
            Error(shader_key==kInvertKey?"Invert backend load failed":shader_key==kBlurKey?"Blur backend load failed":"OldTV backend load failed"); return 1;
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
        try { backend.Release(); } catch (...) { try { Error("Scene CG shader release failed"); } catch (...) {} }
    }
    std::uint32_t ReleaseScript(std::uint32_t) override {
        ReleaseOwned();
        return 0;
    }
    std::uint8_t ReadByte(std::uint32_t token) override { return token == kToken; }
    void SelectTechnique(std::uint32_t, std::string_view name) override {
        if (name != (shader_key==kInvertKey?"techInvert":shader_key==kBlurKey?"techBlur":"techOldTV")) throw std::logic_error("unsupported Scene CG technique");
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
        return static_cast<std::int32_t>(shader_key==kInvertKey?ScreenEffectScript::ApplyInvert(effect,frame,*this)
                                                              :shader_key==kBlurKey?ScreenEffectScript::ApplyBlur(effect,frame,*this)
                                                              :ScreenEffectScript::ApplyOldTV(effect,frame,*this));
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
        draw_ok = shader_key==kInvertKey?backend.DrawInvert():shader_key==kBlurKey?backend.DrawBlur():backend.DrawOldTv();
    }
};

SceneCg::SceneCg(ReadResource read, ISceneCgBackend& backend)
    : impl_(std::make_unique<Impl>(std::move(read), backend)) {}
SceneCg::~SceneCg() { try { Close(); } catch (...) {} }
bool SceneCg::Play(std::int32_t index) {
    auto& p = *impl_;
    p.diagnostic.clear();
    if(index==kTimedScriptIndex) {
        Stop();
        try {
            if(!p.backend.LoadTimed()) { p.Error("timed Scene CG capability unavailable"); return false; }
            p.timed.Start();
            return true;
        } catch(const std::exception& error) { p.Error(error.what()); return false; }
    }
    if(index==kOldTvKey-1 || index==kInvertKey-1 || index==kBlurKey-1) {
        if(p.timed.Active() || (p.effect.loaded && p.shader_key!=index+1))Stop();
    }
    try { return ScriptEffectCallbacks::PlayCallback(index, p) != 0; }
    catch (const std::exception& e) { p.file_open = false; p.allocated = false; p.source.clear(); p.buffer.clear(); p.ReleaseOwned(); p.effect = {}; p.Error(e.what()); return false; }
    catch (...) { p.file_open = false; p.allocated = false; p.source.clear(); p.buffer.clear(); p.ReleaseOwned(); p.effect = {}; p.Error("Scene CG shader load failed"); return false; }
}
void SceneCg::SetFrameElapsed(double elapsed) {
    if(impl_->timed.Active())impl_->timed.SetElapsed(elapsed);
}
void SceneCg::Stop() {
    auto& p = *impl_;
    if(p.timed.Active()) {
        p.timed.Stop();
        try { p.backend.ReleaseTimed(); }
        catch (...) { p.Error("timed Scene CG release failed"); }
    }
    try { GameManagerReset::StopActive(p.dispatcher, p); }
    catch (...) {
        p.ReleaseOwned(); p.effect = {};
        p.dispatcher.active = 0; p.dispatcher.current_key = 0; p.dispatcher.current_handler = 0;
        p.Error("Scene CG shader stop failed");
    }
}
bool SceneCg::Render() {
    auto& p = *impl_;
    if(p.timed.Active()) {
        try { if(p.timed.Render(p.backend))return true; }
        catch(const std::exception& error) { p.Error(error.what()); return false; }
        p.Error("timed Scene CG rendering failed");
        return false;
    }
    if (!Active()) return true;
    try {
        const auto size = p.backend.Dimensions();
        if (size.width <= 0 || size.height <= 0 || !p.backend.CaptureWorld()) {
            p.Error("Scene CG world capture failed"); return false;
        }
        p.draw_ok = false; p.dispatcher.frame_state = kToken;
        GameManagerRenderPasses::Render(p.dispatcher, 0, p);
    }
    catch (...) { p.passes = false; p.selected = false; p.pass_ended = false; p.Error("Scene CG shader draw failed"); return false; }
    if (!p.draw_ok) p.Error("Scene CG shader draw failed");
    return p.draw_ok;
}
void SceneCg::Close() {
    Stop();
    (void)ScreenEffectScript::CleanupSingleScript(impl_->effect, *impl_);
}
void SceneCg::Abandon() {
    const bool timed = impl_->timed.Active();
    if(timed)impl_->timed.Stop();
    const bool owned = std::exchange(impl_->backend_owned, false) || timed;
    impl_->effect = {}; impl_->passes = false; impl_->selected = false; impl_->pass_ended = false;
    impl_->dispatcher.active = 0; impl_->dispatcher.current_key = 0; impl_->dispatcher.current_handler = 0;
    if (owned) { try { impl_->backend.Abandon(); } catch (...) { impl_->Error("Scene CG abandon failed"); } }
}
bool SceneCg::Active() const { return impl_->timed.Active() || (impl_->dispatcher.active > 0 && impl_->effect.enabled != 0); }
std::string_view SceneCg::Diagnostic() const { return impl_->diagnostic; }
}  // namespace pal4::portable
