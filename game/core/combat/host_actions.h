#pragma once

#include <cstdint>

namespace pal4::portable {

struct ChapterHost;
class ChapterCombatRuntime;

// The subset of Combat Entry that already has matching ChapterHost owners.
// Combat-specific UI, saved game flags and cameras remain separate required
// platform services; this class does not stand in for ICombatSceneServices.
class ChapterCombatHostActions final {
public:
    ChapterCombatHostActions(ChapterHost&, ChapterCombatRuntime&);

    void HideConsole();
    [[nodiscard]] bool CloseInteractionHint();
    void AssignRequest(std::uint32_t request_document);

private:
    ChapterHost& host_;
    ChapterCombatRuntime& request_;
};

} // namespace pal4::portable
