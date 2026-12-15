#include "portable_combat_application.h"
#include "application.h"
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
PortableCombatApplication::PortableCombatApplication(std::unique_ptr<ChapterCombatApplication> application)
    :application_(std::move(application)){
    if(!application_)throw std::invalid_argument("Combat bootstrap requires a live application");
}
PortableCombatApplication::~PortableCombatApplication()=default;
ChapterCombatApplication& PortableCombatApplication::Application() noexcept{return *application_;}
void PortableCombatApplication::SetElapsed(float elapsed){application_->SetElapsed(elapsed);}
void PortableCombatApplication::PauseAudio(bool paused) noexcept{application_->PauseAudio(paused);}
void PortableCombatApplication::Close(){application_->Close();}
}
