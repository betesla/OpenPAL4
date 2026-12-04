#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class ObjectMemory;struct OriginalCombatRecord;
// Owns the original 208-byte Stunt schema image and its text allocations in
// the shared logical memory domain. The memory must outlive this object.
class CombatStuntRecordImage final {
public:
    CombatStuntRecordImage(ObjectMemory&,const OriginalCombatRecord&);
    ~CombatStuntRecordImage();
    CombatStuntRecordImage(const CombatStuntRecordImage&)=delete;
    CombatStuntRecordImage& operator=(const CombatStuntRecordImage&)=delete;
    [[nodiscard]] std::uint32_t Address()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
