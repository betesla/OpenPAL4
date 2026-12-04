#include "core/combat/combat_live_stats.h"
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
using namespace pal4;
using namespace pal4::portable;
namespace {
void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct Event { std::string kind; std::int32_t a, b, c; bool operator==(const Event&) const = default; };
struct Events : ICombatLiveStatEvents {
    std::vector<Event> calls;
    bool fail_stat{};
    void MirrorCurrentStat4(std::int32_t value) override { calls.push_back({"mirror",value,0,0}); }
    void HealthStateChanged(std::int32_t old, std::int32_t value) override { calls.push_back({"state",old,value,0}); }
    void BecameAlive() override { calls.push_back({"alive",0,0,0}); }
    void CurrentStatChanged(std::uint32_t index, std::int32_t old, std::int32_t requested) override {
        calls.push_back({"stat",static_cast<std::int32_t>(index),old,requested});
        if (fail_stat) throw std::runtime_error("event failure");
    }
};
}
int main() {
    PlayerPropertyState state{}; state.words[1]=100; state.words[58]=30;
    Events events; CombatLiveStats actor(state,events);
    Check(actor.HealthState()==0 && events.calls.empty(),"constructor must not synthesize health events");
    Check(actor.AddCurrentStat(7,-30)==0,"damage return");
    Check(actor.HealthState()==3,"death health state");
    Check(events.calls==std::vector<Event>{{"state",0,3,0},{"stat",7,30,0}},"death events");
    events.calls.clear();
    Check(actor.SetCurrentStat(7,200)==100,"clamped return");
    Check(events.calls==std::vector<Event>{{"state",3,0,0},{"alive",0,0,0},{"stat",7,0,200}},"revival events");
    events.calls.clear();
    Check(actor.SetCurrentStat(8,150)==100,"SP clamp");
    Check(events.calls==std::vector<Event>{{"stat",8,0,150}},"SP event requested value");
    events.calls.clear();
    Check(actor.SetCurrentStat(10,5)==10 && actor.AddCurrentStat(11,2)==11,"invalid index return");
    Check(events.calls.empty(),"invalid index event");
    Check(actor.SetCurrentStat(4,5)==5,"mirror setter");
    Check(events.calls==std::vector<Event>{{"mirror",5,0,0},{"stat",4,0,5}},"mirror event order");
    events.calls.clear();
    Check(actor.SetCurrentStat(0,std::numeric_limits<std::int32_t>::max())==std::numeric_limits<std::int32_t>::max(),"set wrap operand");
    events.calls.clear();
    Check(actor.AddCurrentStat(0,1)==std::numeric_limits<std::int32_t>::min(),"wrapped addition");
    Check(events.calls==std::vector<Event>{{"stat",0,std::numeric_limits<std::int32_t>::max(),std::numeric_limits<std::int32_t>::min()}},"wrap event");
    events.calls.clear(); events.fail_stat=true;
    bool threw=false; try { (void)actor.SetCurrentStat(7,0); } catch(const std::runtime_error&) { threw=true; }
    Check(threw && actor.CurrentStat(7)==0 && actor.HealthState()==3,"event failure preserves committed state");
    Check(events.calls==std::vector<Event>{{"state",0,3,0},{"stat",7,100,0}},"event failure ordering");
    events.fail_stat=false;events.calls.clear();
    Check(actor.SetHealthState(1u)==1 && actor.HealthState()==1,"explicit revival state");
    Check(events.calls==std::vector<Event>{{"state",3,1,0},{"alive",0,0,0}},"explicit revival order");
    events.calls.clear();
    Check(actor.SetHealthState(3u)==3 && actor.HealthState()==3,"explicit death state");
    Check(events.calls==std::vector<Event>{{"state",1,3,0}},"explicit death event");
    events.calls.clear();
    Check(actor.SetHealthState(3u)==3 && events.calls.empty(),"unchanged health state emitted event");
    Events player_events;CombatLiveStats player(state,player_events,1);
    Check(player.SetHealthState(3u,true)==3 &&
          player_events.calls==std::vector<Event>{{"state",1,3,0}},"Player health-state event");
}
