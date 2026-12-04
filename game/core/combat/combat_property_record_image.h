#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class ObjectMemory;struct OriginalTable;
// Native-layout 168-byte Property image, mapped in portable ObjectMemory.
// All record fields and backing strings remain valid for this object's lifetime.
class CombatPropertyRecordImage final {
public:
 CombatPropertyRecordImage(ObjectMemory&,const OriginalTable&,std::uint32_t id);
 ~CombatPropertyRecordImage();
 CombatPropertyRecordImage(const CombatPropertyRecordImage&)=delete;
 CombatPropertyRecordImage& operator=(const CombatPropertyRecordImage&)=delete;
 [[nodiscard]] std::uint32_t Address()const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
