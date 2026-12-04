#include "core/combat/combat_target_input_owner.h"

#include "core/combat/combat_system_start_render.h"
#include "core/effects/render_system_function_dispatcher.h"
#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_scene_render.h"
#include "core/combat/combat_stage_entry.h"

#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kController = 0x1000u;
constexpr std::uint32_t kCoordinatePair = 0x2000u;
constexpr std::uint32_t kCameraContext = 0x3000u;
constexpr std::uint32_t kRenderSystem = 0x4000u;
constexpr std::uint32_t kMouseCallback = 0x4004u;

void RequireFinite(const std::array<float, 2>& value) {
    for (const auto component : value)
        if (!std::isfinite(component))
            throw std::invalid_argument("Combat pointer coordinate is nonfinite");
}
void RequireFinite(const std::array<float, 3>& value) {
    for (const auto component : value)
        if (!std::isfinite(component))
            throw std::invalid_argument("Combat pointer ray is nonfinite");
}
}

class CombatTargetInputOwner::Impl final :
    public IActorManagerTargetHoverRuntime,
    public ICombatSystemRenderCallbackRuntime,
    public ICombatSystemRenderEventRuntime,
    public IRenderSystemFunctionRuntime {
    struct Hit final {
        std::uint32_t actor{};
        std::array<float, 3> point{};
    };
    struct Iterator final {
        std::vector<std::uint32_t> actors;
        std::vector<CombatActorRegistry::Lease> leases;
        std::size_t index{};
    };

    std::uint32_t combat;
    CombatActorRegistry& registry;
    CombatStageEntry& stage;
    CombatSceneRender& renderer;
    CombatCameraProvider& camera;
    NativeScriptEventRouter& router;
    ICombatTargetInputState& state;
    std::map<std::uint32_t, std::uint32_t> words;
    std::map<std::uint32_t, std::uint8_t> bytes;
    std::map<std::uint32_t, Iterator> iterators;
    std::map<std::uint32_t, Hit> hits;
    std::array<float, 2> screen{};
    std::array<float, 3> ray_start{}, ray_end{};
    std::uint32_t next_iterator{0x10000u}, next_hit{0x20000u};
    std::uint32_t current_callback{};
    ICombatSystemStartRenderRuntime* callback_runtime{};
    bool installed{}, dispatching{}, closed{};

public:
    Impl(std::uint32_t owner, CombatActorRegistry& actors,
         CombatStageEntry& stage_owner, CombatSceneRender& render,
         CombatCameraProvider& camera_owner, NativeScriptEventRouter& events,
         ICombatTargetInputState& input_state)
        : combat(owner), registry(actors), stage(stage_owner), renderer(render),
          camera(camera_owner), router(events), state(input_state) {
        if (!combat || !registry.Size())
            throw std::invalid_argument("Combat target input requires a live system and actor registry");
        words.emplace(kController + 68u, 0u);
        words.emplace(kController + 76u, 0u);
        words.emplace(kController + 60u, kCameraContext);
        bytes.emplace(kController + 80u, 0u);
        bytes.emplace(kController + 82u, 0u);
    }

    ~Impl() {
        if (installed || dispatching || !iterators.empty()) std::terminate();
    }

    void Install(ICombatSystemStartRenderRuntime& runtime) {
        RequireIdle();
        if (installed || stage.PlayerStage().empty())
            throw std::logic_error("Combat input install requires an idle owner and a real Player stage");
        const auto previous = runtime.GetRenderCallback();
        CombatSystemStartRender::Install(combat, runtime);
        callback_runtime = &runtime;
        current_callback = CombatSystemStartRender::kRenderCallback;
        saved_callback = previous;
        installed = true;
    }

    void Close() {
        if (closed) return;
        RequireIdle();
        if (installed) {
            if (!callback_runtime || callback_runtime->GetRenderCallback() != current_callback)
                throw std::logic_error("Combat render callback changed outside target input owner");
            callback_runtime->SetRenderCallback(saved_callback);
            installed = false;
            callback_runtime = nullptr;
        }
        if (!iterators.empty())
            throw std::logic_error("Combat target iterators remain borrowed");
        closed = true;
    }

    std::uint32_t DispatchHover(std::array<float, 2> point,
                                std::array<float, 3> start,
                                std::array<float, 3> end) {
        RequireIdle();
        if (!installed || closed)
            throw std::logic_error("Combat target input callback is not installed");
        RequireFinite(point);
        RequireFinite(start);
        RequireFinite(end);
        if (!camera.Active())
            throw std::logic_error("CombatCamera is not active for target input");
        const auto camera_token = camera.Current();
        if (!camera_token)
            throw std::logic_error("Combat target input has no current camera token");
        words.insert_or_assign(kCameraContext, camera_token);
        dispatching = true;
        struct Guard final {
            Impl& owner;
            ~Guard() {
                owner.hits.clear();
                owner.dispatching = false;
            }
        } guard{*this};
        screen = point;
        ray_start = start;
        ray_end = end;
        RenderSystemFunctionDispatcher dispatcher(*this);
        return dispatcher.DispatchMouse(12u, kCoordinatePair);
    }

    std::uint32_t CurrentTipsActor() const noexcept {
        const auto found = words.find(kController + 68u);
        return found == words.end() ? 0u : found->second;
    }
    bool Installed() const noexcept { return installed; }

    std::uint32_t ReadWord(std::uint32_t address) override {
        if (address == kCoordinatePair)
            return std::bit_cast<std::uint32_t>(screen[0]);
        if (address == kCoordinatePair + 4u)
            return std::bit_cast<std::uint32_t>(screen[1]);
        const auto found = words.find(address);
        if (found == words.end())
            throw std::out_of_range("Combat target input word is not owned");
        return found->second;
    }
    std::uint8_t ReadByte(std::uint32_t address) override {
        if (address == combat + 516u) return state.InputEnabled() ? 0u : 1u;
        const auto found = bytes.find(address);
        if (found == bytes.end())
            throw std::out_of_range("Combat target input byte is not owned");
        return found->second;
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        const auto found = words.find(address);
        if (found == words.end())
            throw std::out_of_range("Combat target input word is not owned");
        found->second = value;
    }
    void WriteByte(std::uint32_t address, std::uint8_t value) override {
        const auto found = bytes.find(address);
        if (found == bytes.end())
            throw std::out_of_range("Combat target input byte is not owned");
        found->second = value;
    }

    std::uint32_t SelectionDialog(std::uint32_t) override {
        throw std::logic_error("portable target hover does not own a command dialog");
    }
    std::uint32_t SetTargetSelected(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("portable target hover does not own selection visuals");
    }
    std::uint32_t CreateSelectionIterator(std::uint32_t, bool) override {
        throw std::logic_error("portable target hover does not enumerate command candidates");
    }
    std::uint32_t CloneSelectionIterator(std::uint32_t) override {
        throw std::logic_error("portable target hover does not clone command candidates");
    }
    void DeleteTemporaryIterator(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("portable target hover has no temporary command iterator");
    }
    bool IteratorHasData(std::uint32_t) override {
        throw std::logic_error("portable target hover has no command iterator");
    }
    bool IteratorAtEnd(std::uint32_t iterator) override {
        const auto& value = iterators.at(iterator);
        return value.index >= value.actors.size();
    }
    std::uint32_t IteratorValue(std::uint32_t iterator) override {
        const auto& value = iterators.at(iterator);
        if (value.index >= value.actors.size())
            throw std::out_of_range("Combat target iterator is at end");
        return value.actors[value.index];
    }
    void IteratorNext(std::uint32_t iterator) override {
        auto& value = iterators.at(iterator);
        if (value.index >= value.actors.size())
            throw std::out_of_range("Combat target iterator is at end");
        ++value.index;
    }
    std::uint32_t DeleteIterator(std::uint32_t iterator,
                                 std::uint32_t flags) override {
        if (flags != 1u || iterators.erase(iterator) != 1u)
            throw std::logic_error("invalid Combat target iterator release");
        return 0u;
    }
    bool TargetStateNotThree(std::uint32_t actor) override {
        return registry.Contains(actor);
    }
    std::uint32_t GameConfigWord(std::uint32_t index) override {
        if (index == 12u) return std::bit_cast<std::uint32_t>(screen[0]);
        if (index == 13u) return std::bit_cast<std::uint32_t>(screen[1]);
        throw std::out_of_range("Combat hover screen coordinate index");
    }
    std::uint32_t ActorRadius(std::uint32_t actor) override {
        if (!registry.Contains(actor)) throw std::out_of_range("unknown Combat actor token");
        return actor;
    }
    std::uint32_t ActorManagerHelper(std::uint32_t context,
        std::uint32_t x, std::uint32_t y, std::uint32_t actor) override {
        if (context != kCameraContext || x != GameConfigWord(12u) ||
            y != GameConfigWord(13u) || !registry.Contains(actor))
            throw std::logic_error("Combat pointer query has invalid camera, point, or actor owner");
        const auto hit = renderer.IntersectActorLine(actor, ray_start, ray_end);
        if (!hit) return 0u;
        if (!next_hit) throw std::overflow_error("Combat target hit token space exhausted");
        const auto token = next_hit++;
        hits.emplace(token, Hit{actor, hit->point});
        return token;
    }
    double DistanceSquared(std::uint32_t hit_token,
                           std::uint32_t camera_token) override {
        if (camera_token != camera.Current())
            throw std::logic_error("Combat target distance requires the active camera token");
        const auto& hit = hits.at(hit_token);
        const auto eye = camera.Pose().eye;
        double result{};
        for (std::size_t index = 0; index < eye.size(); ++index) {
            const double delta = static_cast<double>(hit.point[index]) - eye[index];
            result += delta * delta;
        }
        return result;
    }
    std::uint32_t CreateTipsIterator(bool player) override {
        return CreateIterator(player ? stage.PlayerStage() : stage.Stage());
    }
    std::uint32_t EventRouter() override { return 1u; }
    std::uint32_t DispatchSimple(std::uint32_t owner, std::string_view event,
        std::uint8_t payload, std::uint32_t mode) override {
        if (owner != EventRouter() || event != "hide_monster_tips" ||
            payload != 0u || mode != 1u)
            throw std::logic_error("invalid Combat target hide-tips dispatch");
        return router.Dispatch(event, payload);
    }
    std::uint32_t PreferredTipsIterator() override {
        return CreateIterator(stage.Stage());
    }
    std::uint32_t FallbackTipsIterator() override {
        return CreateIterator(stage.PlayerStage());
    }
    std::uint32_t DispatchActor(std::uint32_t owner, std::string_view event,
        std::uint32_t actor, std::uint32_t mode) override {
        if (owner != EventRouter() || event != "show_monster_tips" ||
            mode != 1u || !registry.Contains(actor))
            throw std::logic_error("invalid Combat target show-tips dispatch");
        return router.Dispatch(event, actor);
    }
    std::uint32_t GetCombatSystem() override { return combat; }
    std::uint32_t ProcessEvent61(std::uint32_t owner,
                                 std::uint32_t argument) override {
        return CombatSystemRenderCallback::ProcessEvent61(owner, argument, *this);
    }
    std::uint32_t ForwardEvent61(std::uint32_t owner,
                                 std::uint32_t argument) override {
        if (owner != combat || argument != kCoordinatePair)
            throw std::logic_error("Combat render input owner or coordinates changed");
        return ActorManagerTargetSelectionController::FindClosestActor(
            kController, *this);
    }
    std::uint32_t GetRenderSystem() override { return kRenderSystem; }
    std::uint32_t ReadSlot(std::uint32_t system,
                           std::uint32_t offset) override {
        if (system != kRenderSystem || offset != 0x54u)
            throw std::logic_error("Combat mouse dispatch requested an unbound render slot");
        return kMouseCallback;
    }
    std::uint32_t Invoke(std::uint32_t function,
                         std::uint32_t argument) override {
        if (function != kMouseCallback || argument != kCoordinatePair || !dispatching)
            throw std::logic_error("Combat mouse callback invoked outside pointer dispatch");
        return CombatSystemRenderCallback::Invoke(argument, *this);
    }

private:
    std::uint32_t saved_callback{};
    std::uint32_t CreateIterator(const std::vector<std::uint32_t>& actors) {
        if (!next_iterator) throw std::overflow_error("Combat target iterator token space exhausted");
        const auto token = next_iterator++;
        Iterator value;
        value.actors = actors;
        value.leases.reserve(actors.size());
        for (const auto actor : value.actors) value.leases.push_back(registry.Retain(actor));
        iterators.emplace(token, std::move(value));
        return token;
    }
    void RequireIdle() const {
        if (closed || dispatching) throw std::logic_error("Combat target input owner is closed or dispatching");
    }
};

CombatTargetInputOwner::CombatTargetInputOwner(std::uint32_t combat,
    CombatActorRegistry& registry, CombatStageEntry& stage,
    CombatSceneRender& renderer, CombatCameraProvider& camera,
    NativeScriptEventRouter& router, ICombatTargetInputState& state)
    : impl_(std::make_unique<Impl>(combat, registry, stage, renderer, camera,
                                  router, state)) {}
CombatTargetInputOwner::~CombatTargetInputOwner() = default;
void CombatTargetInputOwner::Install(ICombatSystemStartRenderRuntime& runtime) {
    impl_->Install(runtime);
}
void CombatTargetInputOwner::Close() { impl_->Close(); }
std::uint32_t CombatTargetInputOwner::DispatchHover(
    std::array<float, 2> screen, std::array<float, 3> start,
    std::array<float, 3> end) {
    return impl_->DispatchHover(screen, start, end);
}
std::uint32_t CombatTargetInputOwner::CurrentTipsActor() const noexcept {
    return impl_->CurrentTipsActor();
}
bool CombatTargetInputOwner::Installed() const noexcept { return impl_->Installed(); }
} // namespace pal4::portable
