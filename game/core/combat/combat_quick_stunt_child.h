#pragma once
#include "core/combat/combat_stunt_effect.h"
#include <cstdint>
namespace pal4::portable {
// Owns one already allocated 76-byte QuickStunt child. Actor and record
// identities are borrowed; CombatStuntEffect retains both actors until Close.
class CombatQuickStuntChild final {
public:
    CombatQuickStuntChild(CombatActorRegistry&,CombatStuntEffectServices,
                          std::uint32_t task,std::uint32_t record,
                          CombatStuntEffectRecord,std::uint32_t source,std::uint32_t target);
    ~CombatQuickStuntChild();
    CombatQuickStuntChild(const CombatQuickStuntChild&)=delete;
    CombatQuickStuntChild& operator=(const CombatQuickStuntChild&)=delete;
    std::uint8_t Start();
    void Close();
private:
    CombatStuntEffect effect_;
    std::uint32_t task_;
    bool attempted_{},closed_{};
};
}
