#pragma once
#include <memory>
#include <optional>
#include <cstdint>
#include <functional>
#include <array>
#include <vector>
#include <iosfwd>
#include <string>
struct SDL_Window;
class ChapterUiSession;
class ChapterUiFrameManager;
namespace pal4::portable {struct ChapterHost;class RenderBackend;class IChapterCombatGraphicsServices;}
namespace pal4::sdl_game {
class Ui;class Media;class ChapterCombatApplication;
struct CombatActorObservation {
    std::uint32_t actor{},record_id{},facet_state{},turn_count{};
    bool player{};
    std::int32_t hp{},mp{},rage{},health_state{};
    std::optional<float> action_progress;
    std::string animation;
    // Effective maximum HP, rage increment, maximum MP, attack, defense,
    // speed, luck and spirit in the original stat order.
    std::array<std::int32_t,8> stats{};
    std::array<std::uint32_t,6> equipment{},equipment_definitions{};
    // Current elemental attack bonuses, in original property words 13–18.
    std::array<std::int32_t,6> attack_bonus{};
};
struct CombatTaskObservation { std::uint32_t task{},actor{}; bool ready{},enabled{}; };
struct CombatSelectorRowObservation {std::uint32_t id{};bool disabled{};std::optional<std::int32_t> display_cost{};};
struct CombatSelectorObservation {
    bool visible{},item{};
    int selected{-1};
    std::vector<CombatSelectorRowObservation> rows;
};
struct CombatInputObservation {
    bool available{},control_started{},target_active{},target_valid{};
    std::uint32_t control_actor{},target{},system_phase{},system_result{};
    std::optional<std::uint32_t> result_step;
    std::uint32_t configured_turn{},configured_monster{},configured_result{};
    std::optional<std::uint32_t> combat_seed;
    std::vector<CombatActorObservation> actors;
    std::vector<CombatTaskObservation> tasks;
    std::vector<std::uint32_t> valid_targets;
    CombatSelectorObservation selector;
};
// Process-owned encounter factory. The host, renderer, window, UI and media
// outlive the factory and every application produced by it.
class ChapterCombatFactory final {
public:
    ChapterCombatFactory(portable::ChapterHost&,Ui&,Media&,portable::RenderBackend&,SDL_Window*,
                         std::optional<std::uint32_t> seed=std::nullopt);
    ChapterCombatFactory(portable::ChapterHost&,Ui&,Media&,portable::RenderBackend&,SDL_Window*,
                         std::unique_ptr<portable::IChapterCombatGraphicsServices>,
                         std::optional<std::uint32_t> seed=std::nullopt);
    ~ChapterCombatFactory();
    ChapterCombatFactory(const ChapterCombatFactory&)=delete;
    ChapterCombatFactory& operator=(const ChapterCombatFactory&)=delete;
    // A supplied manager is borrowed and must outlive the returned application.
    std::unique_ptr<ChapterCombatApplication> Create(ChapterUiSession&,ChapterUiFrameManager* shared_frames=nullptr);
    void Tick(float elapsed,const std::function<void(std::uint32_t)>& observe_end = {});
    CombatInputObservation ObserveInput() const;
    // Call on the game thread at an idle boundary; no simulation is advanced.
    void WriteDebugReport(std::ostream&) const;
    void Retire(ChapterCombatApplication&);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
