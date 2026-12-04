#pragma once

#include "core/base/mode_string_buffer.h"
#include "core/resources/native_string_buffer_runtime.h"
#include "core/characters/npc_info_manager.h"
#include <array>

namespace pal4 {

// IDA 523EE3/523F0B/523F27 and 5247A0: raw record name -> temporary
// Mode string -> pair key -> tree key. Only text buffers use the game heap.
class NativeNameTreeKey final : public IInfoNameKey {
public:
    enum class Purpose { PairInsertion, Lookup };
    NativeNameTreeKey(IStringBufferStorageRuntime& memory, std::string_view name,
                      std::uint8_t mode = 0u, Purpose purpose = Purpose::PairInsertion);
    ~NativeNameTreeKey() override;
    NativeNameTreeKey(const NativeNameTreeKey&) = delete;
    NativeNameTreeKey& operator=(const NativeNameTreeKey&) = delete;
    void CopyTo(std::uint32_t destination) override;
    [[nodiscard]] std::string_view Value() const override;
    [[nodiscard]] std::uint32_t RecordAddress() const noexcept;
    [[nodiscard]] bool UsesStorage(const IStringBufferStorageRuntime& memory) const noexcept {
        return &memory_ == &memory;
    }
    // Copy-construct only the 16-byte Mode key, leaving its trailing payload
    // to the existing pair/tree caller. Reuses StringBuffer::Assign.
    static void CopyRecord(IStringBufferStorageRuntime& memory,
                           std::uint32_t destination, std::uint32_t source);
    [[nodiscard]] static std::string Read(IStringBufferStorageRuntime& memory,
                                          std::uint32_t address);
    static void Cleanup(IStringBufferStorageRuntime& memory, std::uint32_t address);
private:
    IStringBufferStorageRuntime& memory_;
    NativeStringBufferRuntime strings_;
    ModeStringBufferRecord name_{};
    ModeStringBufferRecord pair_{};
};

// Stack/service-owned 20-byte insertion pair, sharing the caller's live name.
class NativeNameTreePair final {
public:
    NativeNameTreePair(IStringBufferStorageRuntime& memory,
                      const NativeNameTreeKey& name, std::uint32_t object);
    ~NativeNameTreePair();
    NativeNameTreePair(const NativeNameTreePair&) = delete;
    NativeNameTreePair& operator=(const NativeNameTreePair&) = delete;
    [[nodiscard]] std::uint32_t Address() const noexcept;
private:
    IStringBufferStorageRuntime& memory_;
    std::array<std::uint32_t, 5> record_{};
};

} // namespace pal4
