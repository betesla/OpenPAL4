#include "core/combat/host_actions.h"

#include "core/combat/runtime.h"
#include "core/session/game_session.h"

#include <stdexcept>

namespace pal4::portable {

ChapterCombatHostActions::ChapterCombatHostActions(
    ChapterHost& host, ChapterCombatRuntime& request)
    : host_(host), request_(request) {}

void ChapterCombatHostActions::HideConsole() {
    host_.console.SetVisibilityWord(0u);
}

bool ChapterCombatHostActions::CloseInteractionHint() {
    if (!host_.interaction_hints)
        throw std::logic_error(
            "Combat Entry requires the ChapterHost InteractionHints owner");
    const auto& view = host_.interaction_hints->View();
    if (!view.visible) return false;
    return host_.interaction_hints->Close(view.generation, view.id);
}

void ChapterCombatHostActions::AssignRequest(
    const std::uint32_t request_document) {
    request_.AssignRequest(request_document);
}

} // namespace pal4::portable
