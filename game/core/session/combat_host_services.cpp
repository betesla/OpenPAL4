#include "combat_host_services.h"
#include "core/combat/combat_system_ui.h"
#include "core/characters/animation_event_queue.h"
#include "core/combat/combat_console_lifecycle.h"
#include "core/characters/native_animation_event_queue_runtime.h"
#include "core/scripting/native_script_event_router.h"
#include "core/scene/application_states.h"
#include "core/combat/composition.h"
#include "core/combat/system_owner.h"
#include "core/combat/cold_owner.h"
#include "core/combat/combat_camera_provider.h"
#include "core/combat/combat_runtime_owner.h"
#include <stdexcept>

namespace pal4::sdl_game {
struct ChapterCombatConsoleQueue::Impl final : IAnimationEventQueueRuntime {
    portable::ObjectMemory& memory;
    IAnimationEventQueueActivityRuntime& activity;
    const std::uint32_t console;
    bool busy{};
    Impl(portable::ChapterCombatSystemOwner& system,portable::ChapterCombatColdOwner& cold,
         IAnimationEventQueueActivityRuntime& owner)
        :memory(system.Memory()),activity(owner),console(cold.GetConsole()) {
        if(!console || memory.ReadDword(console+4u) || cold.ConsoleSubscriptionCount())
            throw std::logic_error("Combat console queue is already constructed or subscribed");
        (void)CombatConsoleLifecycle::Construct(console,*this);
    }
    ~Impl(){if(busy)std::terminate();try{(void)AnimationEventQueue::Destroy(console,*this);}catch(...){std::terminate();}}
    std::uint8_t ReadByte(std::uint32_t a) override{return memory.ReadByte(a);}
    std::uint32_t ReadWord(std::uint32_t a) override{return memory.ReadDword(a);}
    void WriteByte(std::uint32_t a,std::uint8_t v) override{memory.WriteByte(a,v);}
    void WriteWord(std::uint32_t a,std::uint32_t v) override{memory.WriteDword(a,v);}
    std::uint32_t Allocate(std::uint32_t n) override{return memory.Allocate(n);}
    std::uint32_t Free(std::uint32_t a) override{return memory.Free(a);}
    void DeleteAnimation(std::uint32_t a) override{activity.DeleteAnimation(a);}
    void AdvanceAnimation(std::uint32_t a,float d) override{activity.AdvanceAnimation(a,d);}
    void CallAnimationEvent(std::uint32_t a,std::uint32_t v) override{activity.CallAnimationEvent(a,v);}
    std::uint32_t AnimationFinished(std::uint32_t a) override{return activity.AnimationFinished(a);}
    template<class F> void Run(F&& action){
        if(busy)throw std::logic_error("Combat console animation queue reentered");
        struct Guard {bool& busy;~Guard(){busy=false;}} guard{busy};busy=true;action();
    }
};
ChapterCombatConsoleQueue::ChapterCombatConsoleQueue(portable::ChapterCombatSystemOwner& system,
    portable::ChapterCombatColdOwner& cold,IAnimationEventQueueActivityRuntime& activity)
    :impl_(std::make_unique<Impl>(system,cold,activity)){}
ChapterCombatConsoleQueue::~ChapterCombatConsoleQueue()=default;
std::uint32_t ChapterCombatConsoleQueue::Console() const noexcept{return impl_->console;}
bool ChapterCombatConsoleQueue::ReadyForActivityRebind() const{
    return !impl_->busy && !impl_->memory.ReadDword(impl_->console+8u) && !impl_->memory.ReadDword(impl_->console+56u);
}
void ChapterCombatConsoleQueue::Reset(){impl_->Run([&]{(void)AnimationEventQueue::Clear(impl_->console,*impl_);});}
void ChapterCombatConsoleQueue::Update(float elapsed){impl_->Run([&]{(void)AnimationEventQueue::Update(impl_->console,elapsed,*impl_);});}
std::uint32_t ChapterCombatConsoleQueue::Dispatch(std::uint32_t argument){
    std::uint32_t result{};impl_->Run([&]{result=AnimationEventQueue::Dispatch(impl_->console,argument,*impl_);});return result;
}
void ChapterCombatConsoleQueue::Add(std::uint32_t animation,bool owned,bool delayed){
    if(!animation)throw std::invalid_argument("Combat console animation is absent");
    impl_->Run([&]{if(delayed)(void)AnimationEventQueue::AddWithDelay(impl_->console,owned,animation,*impl_);
                    else (void)AnimationEventQueue::Add(impl_->console,owned,animation,*impl_);});
}
ChapterCombatStartConsoleServices::ChapterCombatStartConsoleServices(
    portable::ChapterCombatSystemOwner& system,portable::ChapterCombatColdOwner& cold,
    ChapterCombatConsoleQueue& queue,portable::CombatCameraProvider& camera,NativeScriptEventRouter& router)
    :system_(system),cold_(cold),queue_(queue),camera_(camera),router_(router){
    if(queue_.Console()!=cold_.GetConsole())throw std::invalid_argument("foreign Combat console queue");
}
void ChapterCombatStartConsoleServices::RequireConsole(std::uint32_t value) const{
    if(!value || value!=queue_.Console())throw std::invalid_argument("foreign Combat console");
}
std::uint8_t ChapterCombatStartConsoleServices::ReadByte(std::uint32_t a){
    if(a!=system_.Token()+516u)throw std::invalid_argument("foreign Combat mode");
    return system_.ReadByte(a);
}
std::uint32_t ChapterCombatStartConsoleServices::GetConsole(){return queue_.Console();}
void ChapterCombatStartConsoleServices::ResetConsole(std::uint32_t a){RequireConsole(a);queue_.Reset();}
void ChapterCombatStartConsoleServices::SetupCameraDefaults(){(void)camera_.Setup();}
void ChapterCombatStartConsoleServices::UnsubscribeConsoleEvents(std::uint32_t a){RequireConsole(a);cold_.UnsubscribeConsoleEvents();}
void ChapterCombatStartConsoleServices::SubscribeConsoleEvents(std::uint32_t a){RequireConsole(a);cold_.SubscribeConsoleEvents(a);}
void ChapterCombatStartConsoleServices::DispatchScriptEvent(std::string_view name,std::int32_t value){
    if(name!="combat_reset" || value!=0)throw std::invalid_argument("invalid Combat reset event");
    auto& memory=system_.Memory();const auto payload=memory.Allocate(4);
    struct Release {portable::ObjectMemory& memory;std::uint32_t token;~Release(){(void)memory.Free(token);}} release{memory,payload};
    memory.WriteDword(payload,static_cast<std::uint32_t>(value));
    (void)router_.Dispatch(name,payload);
}
namespace {
[[noreturn]] void WrongOwner() { throw std::logic_error("Combat Start operation bypassed its owning wrapper"); }
}
ChapterCombatHostStartServices::ChapterCombatHostStartServices(
    portable::ChapterApplicationStates& application,portable::ChapterCombatSystemOwner& system,
    ICombatSystemStartConsoleRuntime& console,ICombatSystemUiRuntime& ui,IChapterCombatStartManagers& managers)
    :application_(application),system_(system),console_(console),ui_(ui),managers_(managers) {}
void ChapterCombatHostStartServices::InitializeRequest(std::uint32_t){WrongOwner();}
std::int32_t ChapterCombatHostStartServices::ConfigChildCount(std::uint32_t){WrongOwner();}
std::optional<std::string> ChapterCombatHostStartServices::FindAttributeString(std::uint32_t,std::string_view){WrongOwner();}
std::int32_t ChapterCombatHostStartServices::GetConfigInt(std::uint32_t,std::string_view,std::int32_t){WrongOwner();}
bool ChapterCombatHostStartServices::ColdInitialized(){WrongOwner();}
void ChapterCombatHostStartServices::InitializeCold(){WrongOwner();}
void ChapterCombatHostStartServices::ResetCollections(){WrongOwner();}
void ChapterCombatHostStartServices::ClearRosters(){managers_.ClearCombatRosters();}
void ChapterCombatHostStartServices::ResetConsole(){
    CombatSystemStart::ResetConsoleServices(system_.Token(),console_);
}
bool ChapterCombatHostStartServices::Inactive(){WrongOwner();}
void ChapterCombatHostStartServices::LoadWorld(std::string_view scene,std::string_view area){
    if(scene.empty() || area.empty())throw std::invalid_argument("Combat world identity is empty");
    auto& combat=application_.CombatComposition().Combat();
    if(!combat.WorldLoaded())throw std::logic_error("CombatWorld was not loaded by its owner");
    const auto lease=combat.BorrowWorld();
    if(!lease || lease.Area()!=area)throw std::logic_error("CombatWorld lease does not match the request");
}
void ChapterCombatHostStartServices::InitializeGameManager(){managers_.InitializeCombatGameManager();}
void ChapterCombatHostStartServices::ShowUi(){(void)CombatSystemUi::Show(system_.Token(),ui_);}
void ChapterCombatHostStartServices::CreateMonsters(std::uint32_t,std::int32_t){WrongOwner();}
void ChapterCombatHostStartServices::CreatePlayers(){WrongOwner();}
bool ChapterCombatHostStartServices::HasPlayers(){WrongOwner();}
bool ChapterCombatHostStartServices::CommitReady(std::int32_t){WrongOwner();}
}
