#pragma once
#include "core/effects/particle_random.h"
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
namespace pal4::portable {
enum class CrtRandomSite : std::uint8_t { particle,monster,game };
struct GameplayCrtRandomSnapshot {
    std::uint32_t state{1},seed{1};
    std::uint64_t seeds{},draws{},draws_since_seed{},time_reads{};
};
// Original process CRT stream (73BB5E/73BB68), shared by game-thread
// consumers. Distinct from PAL4's custom combat MT. Uses a configured public
// C++ engine, never the platform's unspecified rand() sequence.
class GameplayCrtRandom final:public ParticleRandom {
public:
    using TimeSource=std::function<std::uint32_t()>;
    explicit GameplayCrtRandom(TimeSource clock={});
    ~GameplayCrtRandom();
    GameplayCrtRandom(const GameplayCrtRandom&)=delete;
    GameplayCrtRandom& operator=(const GameplayCrtRandom&)=delete;
#if defined(__SWITCH__)
    bool IsolatedDraws() const noexcept override {return true;}
#endif
    unsigned Time() override;
    void Seed(unsigned seed) override;
    int Next15() override;
    void Seed(std::uint32_t seed,CrtRandomSite site);
    int Next15(CrtRandomSite site);
    GameplayCrtRandomSnapshot Snapshot() const noexcept;
    // Bounded tracing is opt-in and consumes no RNG/time samples.
    void SetTracing(bool enabled);
    // Explicit same-input diagnostics only, before any time/seed/draw use.
    // The real engine still advances once for every returned controlled input.
    void ConfigureComparisonInput(unsigned value,bool scripted);
    std::optional<unsigned> ComparisonInputValue() const noexcept;
    void WriteReport(std::ostream&,bool include_trace=false) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
