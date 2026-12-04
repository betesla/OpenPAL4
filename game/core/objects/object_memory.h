#pragma once
#include "core/base/string_buffer.h"
#include "core/resources/game_config_state.h"
#include "core/scene/face_path.h"
#include <cstddef>
#include <memory>
#include <span>
namespace pal4::portable {
struct ObjectMemoryLimits {
    std::uint32_t first=0x10000000,limit=0x70000000;
    std::size_t bytes=64u*1024u*1024u,allocations=100000;
};
struct SharedObjectMemoryTag {};
// 单线程对象存储：逻辑身份不复用，数据由标准容器拥有；不是原堆算法重写。
// 外部对象身份必须与分配区间分离。借用Path服务的对象必须先于本存储销毁。
class ObjectMemory final:public IStringBufferStorageRuntime,public IGameConfigMemory {
public:
    explicit ObjectMemory(ObjectMemoryLimits limits={});
    // A per-owner facade over the same address space and allocator.
    ObjectMemory(ObjectMemory& shared,SharedObjectMemoryTag);
    ~ObjectMemory();
    ObjectMemory(const ObjectMemory&)=delete;
    ObjectMemory& operator=(const ObjectMemory&)=delete;
    std::uint32_t Allocate(std::uint32_t bytes) override;
    // Maps a borrowed, stable image into this same logical address domain.
    // The image must remain alive and stationary until UnmapBorrowed.
    std::uint32_t MapBorrowed(std::span<std::uint32_t> words);
    // Object representation of a stable trivially-copyable typed image. Byte
    // access preserves that object's C++ lifetime/type; do not cast it to words.
    // Size must be a nonzero multiple of four; owner unmaps before destruction.
    std::uint32_t MapBorrowedBytes(std::span<std::byte> image);
    bool IsBorrowedRepresentation(std::uint32_t address,std::span<const std::byte> image)const;
    void UnmapBorrowed(std::uint32_t address);
    std::uint32_t Free(std::uint32_t address) override;
    std::uint32_t ReadDword(std::uint32_t address) override;
    void WriteDword(std::uint32_t address,std::uint32_t value) override;
    std::uint8_t ReadByte(std::uint32_t address) const;
    void WriteByte(std::uint32_t address,std::uint8_t value) override;
    std::size_t AllocationCount() const;
    std::size_t OwnedAllocationCount() const;
    std::size_t AllocatedBytes() const;
    // Stable while any facade of this shared address space remains alive.
    const void* AddressSpaceIdentity() const noexcept;
    ID3dFacePathRuntime& Path();
private:
    struct Impl;struct PathRuntime;
    std::shared_ptr<Impl> impl_;
    std::uint64_t owner_{};
    std::unique_ptr<PathRuntime> path_;
};
}
