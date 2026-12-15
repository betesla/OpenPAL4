#include "vulkan_game_over.h"

#include "../../app/sdl/game_over_image.h"
#include "../../app/sdl/frame_platform.h"
#include "core/scene/application_states.h"
#include "core/combat/composition.h"
#include "core/scene/game_over_state.h"
#include "core/session/game_session.h"
#include "core/effects/screen_effect.h"
#include <memory>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
VulkanGameOver::VulkanGameOver(portable::ChapterHost& chapter,
                               portable::RenderBackend& backend,
                               std::function<void()> requestLogo)
    : chapter_(chapter) {
    if (!chapter.application_states || !requestLogo)
        throw std::invalid_argument("Vulkan GameOver requires chapter states and a Logo request handler");

    image_ = std::make_shared<sdl_game::ChapterGameOverImage>(chapter.game_data, backend);
    const auto image = image_;
    auto state = std::make_shared<portable::ChapterGameOverState>(portable::ChapterGameOverServices{
        [&chapter] {
            if (!chapter.game_effect) throw std::logic_error("GameOver screen effect is unavailable");
            chapter.game_effect->ResetRenderParameters();
        },
        [image] { image->OpenPackage(); },
        [image] { image->Load(); },
        [image] { image->ClosePackage(); },
        [image] { image->Release(); },
        [image](auto frame, auto width, auto height, auto alpha) { image->Draw(frame, width, height, alpha); },
        std::move(requestLogo), 800u, 600u
    });
    (void)chapter.application_states->CombatComposition().States().Register(std::move(state));
}

bool VulkanGameOver::Active() const {
    return chapter_.application_states && chapter_.application_states->CurrentStateId() == 7u;
}

void VulkanGameOver::Draw(sdl_game::FramePlatform& presenter) {
    if (!Active()) throw std::logic_error("Vulkan GameOver draw requires state 7");
    chapter_.prepare_scene_target(presenter.RenderWidth(), presenter.RenderHeight());
    image_->PrepareFrame();
    presenter.BeginFrame();
    chapter_.application_states->CombatComposition().States().Render(1u);
}
}
