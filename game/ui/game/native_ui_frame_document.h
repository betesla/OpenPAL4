#pragma once

#include "core/scripting/native_event_document_runtime.h"

namespace pal4 {
// IDA4BBDA1 / UiFrameManagerSingleton::Construct: the XML is an inline member
// of the UI manager image, not a separately allocated root.
class NativeUiFrameDocument final {
public:
    static constexpr std::uint32_t kOffset=0x14cu;
    NativeUiFrameDocument(IStringBufferStorageRuntime& memory,std::uint32_t manager);
    ~NativeUiFrameDocument();
    NativeUiFrameDocument(const NativeUiFrameDocument&)=delete;
    NativeUiFrameDocument& operator=(const NativeUiFrameDocument&)=delete;
    void Reset();
    [[nodiscard]] std::uint32_t Address() const noexcept {return address_;}
    NativeEventDocumentRuntime& Documents() noexcept {return documents_;}
private:
    NativeEventDocumentRuntime documents_;
    std::uint32_t address_{};
};
} // namespace pal4
