#pragma once
#include <cstdint>
#include <memory>
namespace pal4::portable {
class ChapterCombatSystemOwner;
class EffectPlayback;
// Owns the 400-byte Combat manager identity and borrows its effect group.
// Event subscriptions and screen-handler initialization are separate owners.
class CombatActorManagerIdentity final {
public:
    CombatActorManagerIdentity(ChapterCombatSystemOwner&,EffectPlayback&);
    ~CombatActorManagerIdentity();
    CombatActorManagerIdentity(const CombatActorManagerIdentity&)=delete;
    CombatActorManagerIdentity& operator=(const CombatActorManagerIdentity&)=delete;
    [[nodiscard]] std::uint32_t Token() const noexcept;
    [[nodiscard]] EffectPlayback& Effects() const;
    void BindEvent(std::uint32_t index,std::uint32_t subscription,std::uint32_t key);
    void UnbindEvent(std::uint32_t index,std::uint32_t subscription,std::uint32_t key);
    // Call only after manager event consumers have closed and the group drained.
    void Close();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
