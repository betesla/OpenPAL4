#pragma once
#include "core/effects/dialog_manager_lifecycle.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include <set>

namespace pal4::portable {
// Provides the shared DialogManager lifecycle over the same logical trees
// and story storage consumed by the portable settings reader and writer.
class ChapterSettingsTreeRuntime final : public IDialogManagerLifecycleRuntime,
                                         public IDialogManagerCleanupRuntime {
public:
    explicit ChapterSettingsTreeRuntime(NativeDialogSettingsSnapshot& snapshot):snapshot_(snapshot){}
    DialogManagerPrimaryTreeGlobals& CollectionGlobals() noexcept{return collections_;}
    DialogManagerPrimaryTreeGlobals& PrimaryGlobals() noexcept{return primary_;}
    void ConstructTree(DialogManagerState&,std::size_t,DialogTreeKind) override;
    void DestroyTree(DialogManagerState&,std::size_t) override;
    void CleanupArray(DialogManagerState&,std::size_t) override;
    void Reset(DialogManagerState&) override;
    std::uint32_t NodeWord(std::uint32_t,std::size_t) override;
    void SetNodeWord(std::uint32_t,std::size_t,std::uint32_t) override;
    void FreeSubtree(DialogManagerState&,std::uint32_t) override;
    void FirstElement(DialogManagerState&) override;
    std::uint32_t NextNode(std::uint32_t) override;
    void DeleteNode(DialogManagerState&,std::uint32_t) override;
    std::uint32_t FreeMemory(std::uint32_t) override;
    std::uint32_t FirstElementAt(DialogManagerState&,std::size_t) override;
    void DeleteRange(DialogManagerState&,std::size_t,std::uint32_t,std::uint32_t) override;
    void ClearRange(DialogManagerState&,std::size_t,std::uint32_t,std::uint32_t) override;
    void DestroyTreeOnException(DialogManagerState&,std::size_t) override;
private:
    static std::uint32_t Head(std::size_t offset);
    std::size_t Offset(std::uint32_t head) const;
    NativeDialogSettingsSnapshot& snapshot_;
    DialogManagerState* state_{};
    DialogManagerPrimaryTreeGlobals collections_{},primary_{};
    std::set<std::size_t> trees_;
};
}
