#pragma once
#include <array>
#include <cstdint>
#include <memory>
namespace pal4 { class NativeScriptEventRouter; class ICombatGameEventIterationRuntime; }
namespace pal4::portable {
class ChapterCombatSystemOwner;
struct OriginalCombatData;
// Owns the real System+416 image, source CombatPrize records and subscriptions.
// Actor callbacks borrow the actual iteration provider bound after roster creation.
class ChapterCombatGameStats final {
public:
    ChapterCombatGameStats(ChapterCombatSystemOwner&, const OriginalCombatData&, pal4::NativeScriptEventRouter&);
    ~ChapterCombatGameStats();
    ChapterCombatGameStats(const ChapterCombatGameStats&)=delete;
    ChapterCombatGameStats& operator=(const ChapterCombatGameStats&)=delete;
    void BindActors(pal4::ICombatGameEventIterationRuntime*);
    void Reset();
    void Subscribe();
    void Close();
    std::uint32_t Address() const noexcept;
    std::size_t SubscriptionCount() const;
    std::uint32_t Total();
    std::uint32_t Rank(std::int32_t score);
    std::uint32_t UpdateStat(std::uint32_t stat,std::uint32_t increment);
    std::array<std::uint32_t,155> Snapshot() const;
    // Score changes retain the original four-byte payload with logical identity.
    // Its value may only be read during this owner's synchronous typed dispatch.
    std::uint32_t ScoreDelta(std::uint32_t token) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
