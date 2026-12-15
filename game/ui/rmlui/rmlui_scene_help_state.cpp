#include "rmlui_scene_help_state.h"
#include "rmlui_scene_help.h"
#include "core/scene/application_states.h"
#include "core/session/game_session.h"
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
struct RmlSceneHelpState::Impl {
    portable::ChapterHost& host;
    RmlSceneHelp& help;
    std::function<void(float)> draw;
    bool closed{};
};

RmlSceneHelpState::RmlSceneHelpState(portable::ChapterHost& host, RmlSceneHelp& help,
    std::function<void(float)> draw)
    : impl_(std::make_shared<Impl>(Impl{host, help, std::move(draw)})) {
    if (!impl_->draw)
        throw std::invalid_argument("Help state requires a scene renderer");
}

RmlSceneHelpState::~RmlSceneHelpState() {
    try { Close(); } catch (...) { std::terminate(); }
}

bool RmlSceneHelpState::OpenFromHud() {
    auto& p = *impl_;
    if (p.closed || !p.host.scene_ui.hud_visible || !p.host.application_states ||
        p.host.application_states->CurrentStateId() != 1u)
        return false;
    p.help.Show(p.host.scene_ui.help_topic);
    try {
        if (p.host.application_states->OpenModalFrame({&p,
            [&p] { return p.help.Visible(); }, [&p] { p.help.Hide(); }, p.draw}))
            return true;
    } catch (...) {
        p.help.Hide();
        throw;
    }
    p.help.Hide();
    return false;
}

bool RmlSceneHelpState::Active() const noexcept {
    const auto& p = *impl_;
    return !p.closed && p.host.application_states &&
        p.host.application_states->ModalFrameActive(&p);
}

void RmlSceneHelpState::Close() {
    auto& p = *impl_;
    if (Active())
        p.host.application_states->CloseModalFrame(&p);
    p.closed = true;
}
}
