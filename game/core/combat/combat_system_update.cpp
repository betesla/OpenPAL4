#include "core/combat/combat_system_update.h"

#include <bit>
#include <optional>

namespace pal4 {
bool CombatSystemUpdate::RequiresQuickResolution(std::uint8_t inactive,float seconds) noexcept {
    return inactive!=0u && seconds>=20.0f;
}
namespace {

class CandidateLease final {
public:
    CandidateLease(const std::uint32_t candidate,
                   ICombatSystemFrameUpdateServices& runtime)
        : candidate_(candidate), runtime_(runtime) {}
    ~CandidateLease() {
        if (candidate_ != 0u) runtime_.ReleaseCandidate(candidate_, 1u);
    }

    CandidateLease(const CandidateLease&) = delete;
    CandidateLease& operator=(const CandidateLease&) = delete;

private:
    std::uint32_t candidate_;
    ICombatSystemFrameUpdateServices& runtime_;
};

struct ImageState {
    std::uint32_t owner;
    ICombatSystemUpdateServices& services;
    auto Phase() { return services.ReadWord(owner + 508u); }
    auto Result() { return services.ReadWord(owner + 504u); }
    auto Inactive() { return services.ReadByte(owner + 516u); }
    auto Elapsed() { return std::bit_cast<float>(services.ReadWord(owner + 512u)); }
    void Elapsed(float value) { services.WriteWord(owner + 512u, std::bit_cast<std::uint32_t>(value)); }
};

struct TypedState {
    CombatSystemFrameState& state;
    auto Phase() { return state.phase; }
    auto Result() { return state.result; }
    auto Inactive() { return state.inactive; }
    auto Elapsed() { return state.elapsed; }
    void Elapsed(float value) { state.elapsed = value; }
};

template<class State>
std::optional<std::uint32_t> AdvanceFrame(
    const std::uint32_t object, const float delta,
    const std::uint32_t quick_end_payload_seed,
    State storage, ICombatSystemFrameUpdateServices& runtime,
    bool quick_end_requires_active_battle) {
    const auto initial_state = storage.Phase();
    const bool active_battle = initial_state >= 2u && initial_state <= 5u;
    if (active_battle)
        storage.Elapsed(storage.Elapsed() + delta);

    if ((!quick_end_requires_active_battle || active_battle) &&
        CombatSystemUpdate::RequiresQuickResolution(storage.Inactive(), storage.Elapsed())) {
        const auto bucket = runtime.RandomNumber() % 1000u;
        if (bucket >= 500u) {
            const auto candidate = runtime.CreateQuickEndIterator(bucket);
            CandidateLease lease(candidate, runtime);
            if (runtime.GetCandidateCount(candidate) <= 0)
                static_cast<void>(runtime.DispatchScriptEvent(
                    "quick_end", quick_end_payload_seed));
            else
                runtime.RunCandidateAction(
                    runtime.GetCandidateActor(candidate));
        } else {
            static_cast<void>(runtime.DispatchScriptEvent(
                "quick_end", quick_end_payload_seed));
        }
    }

    const auto state = storage.Phase();
    if (state >= 1u && state <= 5u) {
        runtime.UpdateTimedEffects(delta);
        runtime.UpdateActorData(delta);
        runtime.DispatchSystemUpdate(delta);
        static_cast<void>(runtime.UpdateConsoleAnimation(delta));
        const auto inactive = storage.Inactive();
        if (inactive != 0u) return inactive;
        runtime.UpdateWorldAndInput(delta);
        runtime.UpdateGameObject(delta);
        return std::nullopt;
    }
    if (state == 6u) {
        runtime.UpdateTimedEffects(delta);
        if (storage.Inactive() == 0u) {
            runtime.UpdateWorldAndInput(delta);
            static_cast<void>(runtime.UpdateGameObject(delta));
        }
        runtime.UpdateActorData(delta);
        runtime.UpdateConsoleAnimation(delta);
        return std::nullopt;
    }
    if (state == 7u) {
        runtime.CloseCombatUi(object);
        runtime.EndCombat(object);
        runtime.DispatchScriptEvent(
            "close_system", storage.Result());
        return std::nullopt;
    }
    return state - 1u;
}

// Preserves the original raw facade's acquisition count, argument bits and
// incidental returns while sharing all ordering/branches with native Advance.
class LegacyServices final : public ICombatSystemUpdateServices {
public:
    ICombatSystemUpdateRuntime& r;std::uint32_t object,last{};
    LegacyServices(std::uint32_t object,ICombatSystemUpdateRuntime& r):r(r),object(object){}
    std::uint32_t ReadWord(std::uint32_t a)override{return r.ReadWord(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v)override{r.WriteWord(a,v);}
    std::uint8_t ReadByte(std::uint32_t a)override{return r.ReadByte(a);}
    std::uint32_t RandomNumber()override{return r.RandomNumber();}
    std::uint32_t CreateQuickEndIterator(std::uint32_t bucket)override{return r.SelectQuickEndCandidate(r.GetActorManager()+32u,bucket);}
    std::int32_t GetCandidateCount(std::uint32_t a)override{return r.GetCandidateCount(a);}
    std::uint32_t GetCandidateActor(std::uint32_t a)override{return r.GetCandidateActor(a);}
    void RunCandidateAction(std::uint32_t a)override{r.RunCandidateAction(a);}
    void ReleaseCandidate(std::uint32_t a,std::uint32_t f)override{r.ReleaseCandidate(a,f);}
    void DispatchScriptEvent(std::string_view name,std::uint32_t p)override{last=r.DispatchScriptEvent(name,p);}
    void UpdateTimedEffects(float dt)override{r.UpdateTimedEffects(dt);}
    void UpdateActorData(float dt)override{r.UpdateActorData(r.GetActorManager(),std::bit_cast<std::uint32_t>(dt));}
    void DispatchSystemUpdate(float dt)override{r.DispatchSystemUpdate(r.ReadWord(object+396u),std::bit_cast<std::uint32_t>(dt));}
    void UpdateConsoleAnimation(float dt)override{last=r.UpdateConsoleAnimation(dt);}
    void UpdateWorldAndInput(float dt)override{r.UpdateWorldAndInput(dt);}
    void UpdateGameObject(float dt)override{last=r.UpdateGameObject(dt);}
    void CloseCombatUi(std::uint32_t a)override{r.CloseCombatUi(a);}
    void EndCombat(std::uint32_t a)override{r.EndCombat(a);}
};
} // namespace
void CombatSystemUpdate::Advance(std::uint32_t object,float delta,
    std::uint32_t seed,ICombatSystemUpdateServices& services){
    (void)AdvanceFrame(object,delta,seed,ImageState{object,services},services,false);
}

void CombatSystemUpdate::Advance(std::uint32_t owner, float delta,
    std::uint32_t seed, CombatSystemFrameState& state, ICombatSystemFrameUpdateServices& services) {
    // The portable quick-end owner only belongs to an active staged battle.
    // The previous battle's mode and elapsed time can still be present while
    // the result is retiring or the next encounter is awaiting its choice.
    (void)AdvanceFrame(owner,delta,seed,TypedState{state},services,true);
}
std::uint32_t CombatSystemUpdate::Update(std::uint32_t object,float delta,
    std::uint32_t seed,ICombatSystemUpdateRuntime& runtime){
    LegacyServices services(object,runtime);
    const auto immediate=AdvanceFrame(object,delta,seed,ImageState{object,services},services,false);
    return immediate.value_or(services.last);
}

}  // namespace pal4
