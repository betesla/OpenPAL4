#pragma once

#include "core/resources/binary_xml_config.h"
#include "core/scripting/native_event_document_runtime.h"
#include <map>

namespace pal4 {
// Info records own root allocations; this adapter constructs/loads/destroys
// their native XML. Host snapshots are regenerated from that XML on each read.
class NativeInfoDocuments final {
public:
    explicit NativeInfoDocuments(IStringBufferStorageRuntime& memory)
        : memory_(memory), documents_(memory) {}
    std::uint32_t Initialize(std::uint32_t address, std::uint32_t kind);
    void Load(std::uint32_t address, const BinaryXmlConfig& source);
    void Destroy(std::uint32_t address);
    const BinaryXmlConfig* Snapshot(std::uint32_t address);
private:
    BinaryXmlNode Capture(std::uint32_t node);
    IStringBufferStorageRuntime& memory_;
    NativeEventDocumentRuntime documents_;
    std::map<std::uint32_t, BinaryXmlConfig> snapshots_;
};
} // namespace pal4
