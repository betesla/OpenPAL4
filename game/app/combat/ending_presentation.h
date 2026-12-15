#pragma once
#include <cstdint>
#include <functional>
#include <memory>
namespace pal4 {class ICombatSystemUiRuntime;}class ICombatEndingWindowPort;
namespace pal4::portable {class ChapterCombatSystemOwner;class CombatStartOwner;struct ChapterCombatReport;struct OriginalDatabaseCatalogs;struct EquipmentCatalog;}

// The task starter must create and register the real Ending sequence.
class ChapterCombatEndingPresentation final {
public:
    ChapterCombatEndingPresentation(pal4::ICombatSystemUiRuntime&,pal4::portable::ChapterCombatSystemOwner&,
        pal4::portable::CombatStartOwner&,const pal4::portable::OriginalDatabaseCatalogs&,
        const pal4::portable::EquipmentCatalog&,std::function<void()> start_tasks);
    ~ChapterCombatEndingPresentation();
    void BindWindow(ICombatEndingWindowPort&);
    void UnbindWindow();
    // The source remains borrowed through the synchronous combat_prize event.
    void Show(const pal4::portable::ChapterCombatReport&);
    void ProcessPrize(std::uint32_t token);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
