#include "game_object.h"
#include "core/combat/graphics_services.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_actor_manager_identity.h"
#include "core/combat/combat_camera_provider.h"
#include "core/effects/effect_playback.h"
#include "core/effects/effect_system_registry.h"
#include "core/effects/effect_group_renderer.h"
#include "core/scene/application_states.h"
#include <exception>
#include <stdexcept>
#include <utility>
namespace pal4::sdl_game {
namespace {[[noreturn]] void Unbound(){throw std::logic_error("Combat game object operation is not owned by the initialization adapter");}}
ChapterCombatGameObject::ChapterCombatGameObject(portable::ChapterCombatSystemOwner& s,portable::CombatActorManagerIdentity& m,
    portable::EffectSystemRegistry& r,portable::CombatCameraProvider& c,portable::ICombatScreenCatalog& catalog,
    portable::ChapterApplicationStates& application,portable::EffectGroupRenderer& geometry)
    :system_(s),manager_(m),registry_(r),camera_(c),catalog_(catalog),application_(application),geometry_(geometry){
    if(application_.IsShutdown())throw std::invalid_argument("Combat game object requires a live application owner");
    game_token_=system_.Memory().MapBorrowed(game_identity_);
    try{camera_slot_token_=system_.Memory().MapBorrowed(camera_slot_);geometry_.BindPlayback(manager_.Effects());}
    catch(...){if(camera_slot_token_)system_.Memory().UnmapBorrowed(camera_slot_token_);system_.Memory().UnmapBorrowed(game_token_);throw;}
}
ChapterCombatGameObject::~ChapterCombatGameObject(){
    if(registry_.Contains(system_.Memory(),manager_.Token()))std::terminate();
    try{system_.Memory().UnmapBorrowed(camera_slot_token_);system_.Memory().UnmapBorrowed(game_token_);}catch(...){std::terminate();}
}
std::uint32_t ChapterCombatGameObject::ReadWord(std::uint32_t address){return system_.Memory().ReadDword(address);}
void ChapterCombatGameObject::WriteWord(std::uint32_t address,std::uint32_t value){system_.Memory().WriteDword(address,value);}
void ChapterCombatGameObject::WriteByte(std::uint32_t address,std::uint8_t value){system_.Memory().WriteByte(address,value);}
std::uint32_t ChapterCombatGameObject::Allocate(std::uint32_t){Unbound();}
void ChapterCombatGameObject::Free(std::uint32_t){Unbound();}
void ChapterCombatGameObject::InitEffectSystem(std::uint32_t){Unbound();}
void ChapterCombatGameObject::ResetManager(std::uint32_t manager){
    if(manager!=manager_.Token()+260u)throw std::invalid_argument("foreign Combat screen catalog");
    catalog_.Close();
}
void ChapterCombatGameObject::CleanupTree(std::uint32_t,std::uint32_t){Unbound();}
void ChapterCombatGameObject::GetFirstElement(std::uint32_t,std::uint32_t){Unbound();}
std::uint32_t ChapterCombatGameObject::NextNode(std::uint32_t){Unbound();}
void ChapterCombatGameObject::RemoveNode(std::uint32_t,std::uint32_t){Unbound();}
std::uint32_t ChapterCombatGameObject::DestroyEffectSystem(std::uint32_t){Unbound();}
void ChapterCombatGameObject::DisableEffectSystem(std::uint32_t object){
    if(object!=manager_.Token())throw std::invalid_argument("foreign Combat game object");
    registry_.Disable(system_.Memory(),object,manager_.Effects());
}
std::uint32_t ChapterCombatGameObject::GameInstance(){if(application_.IsShutdown())throw std::logic_error("game application is retired");return game_token_;}
std::uint32_t ChapterCombatGameObject::CombatSystem(){return system_.Token();}
std::uint32_t ChapterCombatGameObject::CurrentCameraSlot(std::uint32_t combat){
    if(combat!=system_.Token())throw std::invalid_argument("foreign Combat System");
    camera_slot_[0]=camera_.Current();if(!camera_slot_[0])throw std::logic_error("Combat camera is unavailable");
    return camera_slot_token_;
}
void ChapterCombatGameObject::EnableEffectSystem(std::uint32_t object,std::uint32_t camera,std::uint32_t game_property){
    // The original passes Game+428 as a resource context; 62FEB0 does not read it.
    if(object!=manager_.Token() || camera!=camera_.Current() || game_property!=GameInstance()+428u)
        throw std::invalid_argument("Combat EffectSystem owner, camera or game property differs");
    if(!registry_.Enable(system_.Memory(),object,manager_.Effects(),camera,[this]{geometry_.ClearQueued();}))
        throw std::logic_error("global EffectSystem is not available");
    auto active=camera_.Activate();
    manager_.Effects().SetSceneCamera(camera_.RenderPose(4.f/3.f));
}
std::uint32_t ChapterCombatGameObject::InitializeManagers(std::uint32_t manager){
    if(manager!=manager_.Token()+260u)throw std::invalid_argument("foreign Combat screen catalog");
    catalog_.Initialize();return 1u;
}
void ChapterCombatGameObject::Deinitialize(){
    if(!manager_.Token())throw std::logic_error("Combat game object is retired");
    GameObjectFrameLifecycle::DeinitializeHelper(manager_.Token(),*this);
}
}
