#pragma once

#include "core/characters/monster_combat_handoff.h"
#include <memory>
#include <span>
#include <string>

class TiXmlElement;

namespace pal4::portable {

// The host owns the real state registry, floor lookup and CombatSystem.
// DispatchCombat must synchronously copy the temporary request into state 3.
class IChapterCombatHost {
public:
    virtual ~IChapterCombatHost() = default;
    virtual std::optional<std::int32_t> CurrentStateId() = 0;
    virtual std::string ResolveArenaPath(std::string_view arena) = 0;
    virtual void SetCombatProperty110(std::uint32_t value) = 0;
    virtual void DispatchCombat(std::uint32_t state, const TiXmlElement& request) = 0;
};

class ChapterCombatHandoff final : public IMonsterCombatHandoffServices {
public:
    explicit ChapterCombatHandoff(IChapterCombatHost& host);
    ~ChapterCombatHandoff();
    ChapterCombatHandoff(const ChapterCombatHandoff&) = delete;
    ChapterCombatHandoff& operator=(const ChapterCombatHandoff&) = delete;

    std::optional<std::int32_t> CurrentStateId() override;
    void CreateDocument(std::string_view root) override;
    std::string ResolveArenaPath(std::string_view arena) override;
    void ClearStateNames() override;
    void AddStateName(std::string_view name) override;
    std::size_t StateNameCount() override;
    void SetCombatWorld(std::string_view node, std::string_view path,
                        std::uint32_t mode, std::int32_t count) override;
    void SetCombatMonster(std::uint32_t id, std::uint32_t value,
                          std::uint32_t group) override;
    void EnterState(std::uint32_t id) override;
    std::int32_t DestroyDocument() noexcept override;

    [[nodiscard]] std::span<const std::string> StateNames() const noexcept;
    [[nodiscard]] bool DocumentOpen() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
