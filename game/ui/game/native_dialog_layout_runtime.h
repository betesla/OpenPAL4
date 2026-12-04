#pragma once
#include "ui/game/dialog_layout_base.h"
#include "core/resources/native_string_buffer_runtime.h"
#include <functional>
#include <string_view>

namespace pal4 {
struct NativeDialogLayoutServices {
    std::function<void()> begin_scripts,end_scripts;
    std::function<std::string(std::string_view)> to_utf8;
    std::function<std::uint32_t(std::string_view,std::string_view,std::string_view)> load_layout;
    // Optional actual DLL path temporary, constructed after package entry and
    // before retained-prefix assignment, then used by load_layout.
    std::function<void(std::string_view)> prepare_path;
    std::function<void()> release_path;
};
// Actual base-name/prefix storage for a caller-owned native frame image.
// The frame/storage/services must outlive this adapter. The caller destroys
// its DLL window before ReleaseFields; Load rolls back strings on failure.
class NativeDialogLayoutRuntime final : public IDialogLayoutRuntime {
public:
    NativeDialogLayoutRuntime(IStringBufferStorageRuntime&,NativeDialogLayoutServices);
    ~NativeDialogLayoutRuntime();
    std::uint32_t Load(std::uint32_t object,const std::string& layout,
                       const std::string* prefix=nullptr,const std::string* name_override=nullptr);
    void ReleaseFields(std::uint32_t object);
    std::string_view Text(std::uint32_t field) const;
    std::uint8_t IndeterminateBufferByte() override;
    void WriteByte(std::uint32_t,std::uint8_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    void SetErrorFlag(std::uint32_t,std::uint32_t) override;
    bool AllocateBuffer(std::uint32_t,std::uint32_t,bool) override;
    void CopyBytes(std::uint32_t,const std::string&) override;
    void SetBufferSize(std::uint32_t,std::uint32_t) override;
    void AppendBuffer(std::uint32_t,const std::string&) override;
    std::string ReadBuffer(std::uint32_t) override;
    void ProcessPkScripts() override;
    void CleanupPkScripts() override;
    std::string ConvertToUtf8(const std::string&) override;
    std::uint32_t LoadWindowLayout(const std::string&,const std::string&,const std::string&) override;
    void CleanupBuffer(std::uint32_t) override;
private:
    StringBufferState Read(std::uint32_t) const;
    void Publish(std::uint32_t,const StringBufferState&);
    void ReleasePath();
    IStringBufferStorageRuntime& memory_;
    NativeStringBufferRuntime strings_;
    NativeDialogLayoutServices services_;
    bool scripts_{};
    bool path_{};
    std::uint32_t loading_object_{};
};
} // namespace pal4
