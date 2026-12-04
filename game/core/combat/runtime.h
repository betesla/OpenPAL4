#pragma once

#include "core/combat/handoff.h"
#include <cstdint>
#include <functional>
#include <memory>

namespace pal4::portable {

// Owns the temporary dispatch document and the copy assigned to state 3.
// Handles are logical IDs, never truncated host pointers.
class ChapterCombatRuntime final : public IChapterCombatHost {
public:
    using State = std::function<std::optional<std::int32_t>()>;
    using Arena = std::function<std::string(std::string_view)>;
    using Property = std::function<void(std::uint32_t)>;
    // Must synchronously route to the registered PALIV_COMBAT Entry.
    using Dispatch = std::function<void(std::uint32_t, std::uint32_t)>;

    ChapterCombatRuntime(State state, Arena arena, Property property, Dispatch dispatch);
    ~ChapterCombatRuntime();
    ChapterCombatRuntime(const ChapterCombatRuntime&) = delete;
    ChapterCombatRuntime& operator=(const ChapterCombatRuntime&) = delete;

    std::optional<std::int32_t> CurrentStateId() override;
    std::string ResolveArenaPath(std::string_view arena) override;
    void SetCombatProperty110(std::uint32_t value) override;
    void DispatchCombat(std::uint32_t state, const TiXmlElement& request) override;

    // Called by the actual ICombatSceneServices::AssignRequest implementation.
    void AssignRequest(std::uint32_t dispatch_handle);
    [[nodiscard]] std::uint32_t AssignedRequest() const noexcept;
    [[nodiscard]] const TiXmlElement& Resolve(std::uint32_t handle) const;
    // Call only after state Leave and all request consumers have stopped.
    void ClearAssignedRequest();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
