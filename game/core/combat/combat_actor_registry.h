#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace pal4::portable {
class CombatMonsterModel;
class CombatPlayerModel;
enum class CombatActorKind {monster,player};

// The single Combat event domain maps logical payloads to real borrowed model
// owners. It contains no x86 actor image and does not own the models. Retire
// subscribers and memberships before unregistering; unregister before model
// destruction. Active leases block unregister. A registry must outlive every
// lease, roster and event consumer using it.
class CombatActorRegistry final {
public:
    class Lease final {
    public:
        Lease() noexcept=default;
        ~Lease();
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
        Lease(Lease&&) noexcept;
        Lease& operator=(Lease&&) noexcept;
        void Reset() noexcept;
    private:
        friend class CombatActorRegistry;
        Lease(CombatActorRegistry& owner,std::uint32_t id) noexcept:owner_(&owner),identity_(id){}
        CombatActorRegistry* owner_{};
        std::uint32_t identity_{};
    };
    CombatActorRegistry();
    ~CombatActorRegistry();
    CombatActorRegistry(const CombatActorRegistry&)=delete;
    CombatActorRegistry& operator=(const CombatActorRegistry&)=delete;
    std::uint32_t Register(CombatMonsterModel&);
    std::uint32_t Register(CombatPlayerModel&);
    void Unregister(std::uint32_t);
    [[nodiscard]] Lease Retain(std::uint32_t);
    [[nodiscard]] bool Contains(std::uint32_t) const noexcept;
    [[nodiscard]] std::size_t BorrowCount(std::uint32_t) const;
    [[nodiscard]] CombatActorKind Kind(std::uint32_t) const;
    [[nodiscard]] CombatMonsterModel& Monster(std::uint32_t) const;
    [[nodiscard]] CombatPlayerModel& Player(std::uint32_t) const;
    [[nodiscard]] std::optional<std::uint32_t> Find(const CombatMonsterModel&) const noexcept;
    [[nodiscard]] std::optional<std::uint32_t> Find(const CombatPlayerModel&) const noexcept;
    [[nodiscard]] std::size_t Size() const noexcept;
    [[nodiscard]] std::vector<std::uint32_t> ActorIds() const;
private:
    void Release(std::uint32_t) noexcept;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
