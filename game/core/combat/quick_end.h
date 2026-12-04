#pragma once
#include <cstdint>
#include <memory>
#include <string_view>

namespace pal4 {class NativeScriptEventRouter;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatStartOwner;class CombatSkillExecution;class CombatSkillSystemOwner;
class CombatTaskQueue;class ICombatDeathLifecycle;

// Original Player actor slot 552. Its actual actor/event owner must implement
// this; a missing Fled lifecycle is not a successful quick-end action.
class ICombatQuickEndFled {
public:
    virtual ~ICombatQuickEndFled()=default;
    virtual void Fled(std::uint32_t actor)=0;
};

// Borrows the live battle owners; close before the stage, roster and router.
// Handles the registered quick_end event only; it never initiates a shortcut.
class ChapterCombatQuickEnd final {
public:
    ChapterCombatQuickEnd(ChapterCombatSystemOwner&,CombatStartOwner&,CombatSkillSystemOwner&,CombatSkillExecution&,
                          CombatTaskQueue&,ICombatDeathLifecycle&,NativeScriptEventRouter&,ICombatQuickEndFled&);
    ~ChapterCombatQuickEnd();
    ChapterCombatQuickEnd(const ChapterCombatQuickEnd&)=delete;
    ChapterCombatQuickEnd& operator=(const ChapterCombatQuickEnd&)=delete;
    std::uint32_t CreateCandidate(std::uint32_t bucket);
    std::int32_t CandidateCount(std::uint32_t iterator);
    std::uint32_t CandidateActor(std::uint32_t iterator);
    void RunCandidate(std::uint32_t actor);
    void ReleaseCandidate(std::uint32_t iterator,std::uint32_t deleting_flag);
    void DispatchEvent(std::string_view name,std::uint32_t payload);
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
