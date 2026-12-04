#pragma once
#include <memory>
namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class CombatActorRegistry;class CombatJointEventOwner;
// Owns the original UI control effect subscriptions; borrowed owners outlive it.
class CombatManagerControlEvents final {
public:
    CombatManagerControlEvents(ChapterCombatSystemOwner&,CombatActorManagerIdentity&,
        CombatActorRegistry&,CombatJointEventOwner&,pal4::NativeScriptEventRouter&);
    ~CombatManagerControlEvents();
    CombatManagerControlEvents(const CombatManagerControlEvents&)=delete;
    CombatManagerControlEvents& operator=(const CombatManagerControlEvents&)=delete;
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
