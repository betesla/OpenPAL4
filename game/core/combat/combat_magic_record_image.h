#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class ObjectMemory;struct OriginalCombatRecord;
// Original 152-byte Magic image and owned text descriptors in logical memory.
class CombatMagicRecordImage final {
public:
    CombatMagicRecordImage(ObjectMemory&,const OriginalCombatRecord&);
    ~CombatMagicRecordImage();
    CombatMagicRecordImage(const CombatMagicRecordImage&)=delete;
    CombatMagicRecordImage& operator=(const CombatMagicRecordImage&)=delete;
    [[nodiscard]] std::uint32_t Address()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
