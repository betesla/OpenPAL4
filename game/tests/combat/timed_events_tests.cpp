#include "core/combat/system_owner.h"
#include "core/combat/timed_events.h"
#include "core/scripting/timed_callback_owner.h"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace pal4::portable;
static void Check(bool condition) { if(!condition) throw std::runtime_error("Combat timed events check failed"); }
int main() {
    try {
        ChapterCombatSystemOwner system;
        const auto before = system.Memory().AllocationCount();
        {
            ChapterCombatTimedEvents events(system);
            Check(system.ReadWord(system.Token()+412u)==events.Address());
            std::vector<int> calls;
            auto owner=std::make_shared<int>(3);
            std::weak_ptr<int> weak=owner;
            events.Schedule("one",1.0f,[owner,&calls]{ calls.push_back(*owner); });
            events.Repeat("timer",1.0f,[&]{ calls.push_back(4); });
            owner.reset();
            Check(!weak.expired() && events.EventCount()==1u && events.TimerCount()==1u);
            events.Update(1.0f);
            Check(calls.empty()); // Equality only decrements to zero.
            events.Update(0.25f);
            Check(calls==std::vector<int>({3,4}) && weak.expired());
            Check(events.EventCount()==1u && events.TimerCount()==1u && events.CallbackCount()==1u);
            events.Update(0.0f);
            Check(events.EventCount()==1u);
            events.Update(0.25f);
            Check(events.EventCount()==0u && calls.size()==2u);
            std::vector<int> releases;
            auto event_life=std::shared_ptr<int>(new int(1),[&](int* p){releases.push_back(*p);delete p;});
            auto timer_life=std::shared_ptr<int>(new int(2),[&](int* p){releases.push_back(*p);delete p;});
            events.Schedule("same",0.1f,[event_life]{ (void)event_life; });
            events.Repeat("same",0.5f,[timer_life]{ (void)timer_life; });
            event_life.reset(); timer_life.reset();
            events.ReleaseCallbacks();
            Check(releases==std::vector<int>({1,2}));
            Check(events.EventCount()==1u && events.TimerCount()==2u && events.CallbackCount()==0u);
            events.Update(0.0f);
            Check(events.EventCount()==1u && events.TimerCount()==2u);
            events.Update(0.01f);
            Check(events.EventCount()==0u && events.TimerCount()==0u && calls.size()==2u);
            events.Schedule("throws",0.0f,[]{ throw std::runtime_error("callback"); });
            bool threw{};
            try { events.Update(0.1f); } catch(const std::runtime_error&) { threw=true; }
            Check(threw && events.EventCount()==1u && events.CallbackCount()==1u);
            Check(events.CancelEvent("throws")==1u && events.CallbackCount()==0u);
            events.Update(0.1f);
            Check(events.EventCount()==0u);
            events.Repeat("self",0.1f,[&]{ ++calls.emplace_back(0); Check(events.CancelTimer("self")==1u); });
            events.Update(0.2f);
            Check(events.TimerCount()==1u && events.CallbackCount()==0u);
            events.Update(0.1f);
            Check(events.TimerCount()==0u);
            events.Close();
            Check(system.ReadWord(system.Token()+412u)==0u);
        }
        Check(system.Memory().AllocationCount()==before);
        const auto ui=system.Memory().Allocate(420u);
        {
            ChapterCombatTimedEvents combat(system);
            TimedCallbackOwner ui_queue(system.Memory(),ui+416u);
            Check(combat.Address()!=ui_queue.Address() &&
                  system.Memory().ReadDword(ui+416u)==ui_queue.Address());
            unsigned combat_calls{},ui_calls{};
            combat.Schedule("same",1.0f,[&]{++combat_calls;});
            ui_queue.Schedule("same",1.0f,[&]{++ui_calls;});
            ui_queue.Update(0.75f);
            combat.Update(0.5f);
            Check(combat.CancelEvent("same")==1u && ui_queue.CallbackCount()==1u);
            ui_queue.Update(0.25f);
            Check(ui_calls==0u && combat_calls==0u);
            ui_queue.Update(0.01f);
            Check(ui_calls==1u && combat_calls==0u);
            combat.Close();
            Check(system.ReadWord(system.Token()+412u)==0u &&
                  system.Memory().ReadDword(ui+416u)==ui_queue.Address());
        }
        Check(system.Memory().ReadDword(ui+416u)==0u);
        (void)system.Memory().Free(ui);
        Check(system.Memory().AllocationCount()==before);
        std::cout << "chapter Combat timed events passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
