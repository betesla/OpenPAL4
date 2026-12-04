#pragma once
#include "core/saves/save_window_lifecycle.h"
#include <filesystem>
#include <memory>
#include <cstdint>
namespace pal4 {
namespace portable {class SlotListView;}
class NativeCeguiUiSession;
class NativeGameDatabase;
class DialogManagerState;
// Owns legacy DLL rows or typed rows for an injected SlotListView. Borrowed UI,
// database, UI and globals outlive Close; reset the list before freeing rows.
class NativeSaveWindowPage final {
public:
    NativeSaveWindowPage(NativeCeguiUiSession&,SaveWindowState&,const NativeGameDatabase&,
        const std::filesystem::path& archive_root,const DialogManagerState&,
        std::shared_ptr<portable::SlotListView> view={});
    ~NativeSaveWindowPage();
    NativeSaveWindowPage(const NativeSaveWindowPage&)=delete;
    NativeSaveWindowPage& operator=(const NativeSaveWindowPage&)=delete;
    void Populate(std::int32_t page,bool reset);
    void Close();
    std::uint32_t HoverItem() const;
    std::uint32_t ItemWord(std::uint32_t item,std::uint32_t offset) const;
private:
    class Runtime;
    std::unique_ptr<Runtime> runtime_;
};
}
