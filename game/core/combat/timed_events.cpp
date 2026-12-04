#include "core/combat/timed_events.h"
#include "core/combat/system_owner.h"
#include "core/scripting/timed_callback_owner.h"

#include <utility>

namespace pal4::portable {
ChapterCombatTimedEvents::ChapterCombatTimedEvents(ChapterCombatSystemOwner& system)
    : impl_(std::make_unique<TimedCallbackOwner>(system.Memory(), system.Token()+412u)) {}
ChapterCombatTimedEvents::~ChapterCombatTimedEvents() = default;
void ChapterCombatTimedEvents::Schedule(std::string_view n,float d,Callback c){impl_->Schedule(n,d,std::move(c));}
void ChapterCombatTimedEvents::Repeat(std::string_view n,float d,Callback c){impl_->Repeat(n,d,std::move(c));}
std::uint32_t ChapterCombatTimedEvents::CancelEvent(std::string_view n){return impl_->CancelEvent(n);}
std::uint32_t ChapterCombatTimedEvents::CancelTimer(std::string_view n){return impl_->CancelTimer(n);}
void ChapterCombatTimedEvents::Update(float elapsed){impl_->Update(elapsed);}
void ChapterCombatTimedEvents::ReleaseCallbacks(){impl_->ReleaseCallbacks();}
void ChapterCombatTimedEvents::Close(){impl_->Close();}
std::uint32_t ChapterCombatTimedEvents::Address()const noexcept{return impl_->Address();}
std::uint32_t ChapterCombatTimedEvents::EventCount()const noexcept{return impl_->EventCount();}
std::uint32_t ChapterCombatTimedEvents::TimerCount()const noexcept{return impl_->TimerCount();}
std::size_t ChapterCombatTimedEvents::CallbackCount()const noexcept{return impl_->CallbackCount();}
}
