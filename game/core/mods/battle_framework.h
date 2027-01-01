#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods {
struct BattleEffect {
    std::string id,name,trigger;
    int duration{},maxStacks{},hp{},mp{},attack{},defense{},reflect{};
    bool refresh{},skip{},dispellable{};
};
struct BattleStatus {
    std::size_t definition{},source{},applied{};
    int stacks{},remaining{};
};
struct BattleUnit {
    std::string id,name;
    bool enemy{};
    std::int32_t hp{},max_hp{},mp{},max_mp{},attack{},defense{},speed{};
    std::vector<std::string> skills; // Empty means the shared skill list.
    bool guarding{};
    int poison{},stun{};
    std::vector<BattleStatus> effects;
};
enum class BattleOutcome { Playing, Victory, Defeat, Escape };
enum class BattleCommand { Attack, Skill, Guard, Escape, Swap };
struct BattleSkill {
    std::string id,name,target,status;
    int power{},cost{},duration{};
    std::string partnerSkill;
    int partnerCost{},partnerPower{100},window{1000000};
    bool effectOnly{};
    std::vector<std::size_t> apply,dispel;
};
struct BattleAction {
    BattleCommand command{};
    std::size_t target{},skill{};
};
struct BattleEvent {
    std::size_t turn{},actor{},target{};
    std::string kind;
    int amount{};
};
struct BattleRules {
    std::vector<BattleSkill> skills;
    bool rounds{},escape{},automatic{},tactical{};
    int max_turns{1024};
    std::vector<int> positions,rating;
    bool skip{};
    std::string ai;
    std::vector<BattleEffect> effects;
};
BattleRules ParseBattleFramework(std::string_view text);

// Simulation owns a private copy. No borrowed gameplay references or world
// mutations until the single validated commit boundary.
class BattleFramework {
public:
    using Policy=std::function<std::int32_t(std::string_view,std::int32_t)>;
    // The decision provider receives a value copy, never pointers into the combat registry.
    using Decision=std::function<std::string(std::string_view,std::string_view)>;
    void set_decision(Decision decide,bool allowEscape);
    std::string snapshot() const;
    using Commit=std::function<void(BattleOutcome,const std::vector<BattleUnit>&)>;
    BattleFramework(std::string_view text,std::vector<BattleUnit> units,Policy policy);
    const BattleRules& rules() const noexcept {return rules_;}
    const std::vector<BattleUnit>& units() const noexcept {return units_;}
    const std::vector<BattleEvent>& events() const noexcept {return events_;}
    BattleOutcome outcome() const noexcept {return outcome_;}
    std::size_t turn() const noexcept {return turn_;}
    std::size_t actor() const noexcept {return actor_;}
    bool committed() const noexcept {return committed_;}
    std::vector<std::size_t> targets(BattleCommand command,std::size_t skill=0) const;
    void act(BattleAction action);
    void auto_turn();
    std::uint64_t due(std::size_t i) const {return due_.at(i);}
    std::size_t position(std::size_t i) const {return positions_.at(i);}
    int rating() const;
    void commit(const Commit& apply);
private:
    std::size_t partner(const BattleSkill&) const;
    std::uint64_t period(std::size_t i) const;
    std::vector<std::size_t> positions_;
    void select();
    void apply(BattleAction action);
    void event(std::size_t target,std::string kind,int amount=0);
    void check_outcome();
    void down(std::size_t target);
    void attach(std::size_t target,const BattleSkill& skill);
    bool trigger(std::size_t target,std::string_view phase,int damage=0);
    void finish_turn();
    int stat(std::size_t index,bool attack)const;
    BattleAction decide() const;
    Decision decision_;
    bool allowEscape_{true};
    BattleRules rules_;
    std::vector<BattleUnit> units_;
    std::vector<BattleEvent> events_;
    std::vector<std::uint64_t> due_;
    std::vector<int> initiative_;
    Policy policy_;
    BattleOutcome outcome_{BattleOutcome::Playing};
    std::size_t turn_{},actor_{};
    bool committed_{},committing_{};
};
}
