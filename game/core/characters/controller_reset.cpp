#include "core/characters/controller.h"
#include "core/characters/pal_actor_control_reset.h"
#include "core/characters/actor_control_mode_conditional.h"
#include "core/characters/actor_control_movement_mode.h"
#include "core/characters/actor_control_motion.h"
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace pal4::portable {
bool IControllerResetServices::InvincibilityEffectActive(std::uint32_t* handle) {
    if(handle[1])throw std::logic_error("controller invincibility reset is not bound");
    return false;
}
void IControllerResetServices::StopInvincibilityEffect(std::uint32_t*) {throw std::logic_error("controller invincibility stop is not bound");}
void IControllerResetServices::RefreshInvincibility(float) {throw std::logic_error("controller invincibility refresh is not bound");}
void IControllerResetServices::RequireMovementFrame(){throw std::logic_error("controller movement frame is not bound");}
void IControllerResetServices::UpdateMovementFrame(){throw std::logic_error("controller movement frame is not bound");}
std::uint32_t IControllerResetServices::PetIdentity()const{throw std::logic_error("controller pet owner is not bound");}
bool IControllerResetServices::PetEnabled(std::uint32_t)const{throw std::logic_error("controller pet owner is not bound");}
namespace {
[[noreturn]] void Missing(){throw std::logic_error("active controller effect/pet reset is not bound");}
struct Runtime {
    ControllerState& state;
    IControllerResetServices& services;
    pal4::PalActorControlState& image;
    void SetCursor(std::string_view name){
        if(name!="default.cur")throw std::logic_error("invalid reset cursor");
        // The original writes mode/vectors before its first external call.
        state.enabled=image.words[0]!=0;state.transient={};state.input_vector={};
        services.SetDefaultCursor();
    }
    void ProcessInput(pal4::PalActorControlState&) {
        // 423D90 -> input ResetActor, database ResetDialog, motion Reset.
        image.words[183]=0;
        std::array<std::uint32_t,18> motion_words;std::copy_n(image.words.begin()+165,18,motion_words.begin());
        auto motion=std::bit_cast<pal4::ActorControlMotionState>(motion_words);(void)pal4::ActorControlMotion::Reset(motion);
        motion_words=std::bit_cast<std::array<std::uint32_t,18>>(motion);std::copy(motion_words.begin(),motion_words.end(),image.words.begin()+165);
        state.input.result=0;state.input.pending[3]=0;
        state.database.flags[0]=0;state.database.flags[2]=0;state.database.flags[3]=1;
        state.database.actor=state.actor;
        state.motion.active=false;state.motion.pending=false;state.motion.mode=0;state.motion.reached=true;
        if(state.actor)state.animation_scale=1;
    }
    void ProcessInputAndClearVector(pal4::PalActorControlState&) {
        // 423E50 -> input reset without animation, database ResetWithUi.
        state.input.result=0;state.input.pending[3]=0;
        services.HideInteractionUi();
        state.database.flags[0]=0;state.database.flags[1]=0;state.database.flags[2]=0;state.database.flags[3]=1;
        state.database.actor=state.actor;state.input_vector={};
        if(state.actor)state.animation_scale=1;
    }
    void InitializeInputState(){services.ClearPlatformInput();}
    void ProcessMonsters(){services.SetMonsterPursuitStopped(true);}
    void ClearMonsterFlags(){services.SetMonsterPursuitStopped(false);}
    void SetActorAnimationFlag(std::uint32_t,std::uint32_t){state.animation_scale=1;}
    bool DialogNeedsUpdate(std::uint32_t* dialog){
        if(dialog==image.words.data()+279)return services.FlashEffectActive();
        if(dialog==image.words.data()+186)return services.InvincibilityEffectActive(dialog);
        Missing();
    }
    void UpdateDialog(std::uint32_t* dialog){if(dialog==image.words.data()+279)services.StopFlashEffect();else if(dialog==image.words.data()+186)services.StopInvincibilityEffect(dialog);else Missing();}
    void SetModeParameters(std::uint32_t* component,std::uint32_t mode,std::uint32_t actor){
        if(component!=image.words.data()+23 || actor!=image.words[1])throw std::logic_error("controller mode identity mismatch");
        state.input.mode=mode;(void)pal4::ApplyActorMovementMode(mode,state.input.multiplier,state.input.speed);
    }
    std::uint32_t FindMovementFrame(){services.RequireMovementFrame();return 1;}
    void UpdateCharacterMovementState(std::uint32_t frame){if(frame!=1)throw std::invalid_argument("foreign movement frame");services.UpdateMovementFrame();}
    void UpdateGameStateConditional(pal4::PalActorControlState& control,std::uint32_t mode){pal4::ApplyActorControlModeConditional(control,mode,*this);}
    void UpdateGameStateAndUi(pal4::PalActorControlState&,std::uint32_t actor){
        if(!actor || !state.actor || actor!=*state.actor+1)throw std::logic_error("controller flash actor mismatch");
        services.UpdateFlashEffect(*state.actor,state.input.mode);
    }
    void UpdateDialogStatus(pal4::PalActorControlState&,std::uint32_t seconds){services.RefreshInvincibility(std::bit_cast<float>(seconds));}
    std::uint32_t GetPetManager(){return services.PetIdentity();}
    bool PetActive(std::uint32_t pet){return services.PetEnabled(pet);}
    std::uint32_t GetArenaManager(){Missing();}
    void ScriptPetOnRemove(std::uint32_t){Missing();}
    void PetVirtualRemove(std::uint32_t){Missing();}
    std::uint32_t ResetPet(std::uint32_t){Missing();}
    void PetVirtualLoad(std::uint32_t,std::string_view,std::string_view,std::uint32_t){Missing();}
    void InitializePetData(std::uint32_t,std::uint32_t){Missing();}
    void SetPetStateFlag(std::uint32_t,std::uint32_t){Missing();}
    std::uint32_t ScriptPetOnAdd(std::uint32_t){Missing();}
};
}
void ActorController::SetOriginalModeConditional(std::uint32_t mode,IControllerResetServices& services) {
    if(!Initialized())throw std::logic_error("controller mode before initialization");
    Runtime runtime{state_,services,*original_};
    try{pal4::ApplyActorControlModeConditional(*original_,mode,runtime);}catch(...){SyncOriginalInput();throw;}
    SyncOriginalInput();
}
void ActorController::ResetAndSync(bool enabled,IControllerResetServices& services) {
    if(!Initialized())throw std::logic_error("controller reset before initialization");
    auto& image=*original_;
    image.words[0]=state_.enabled;image.words[1]=state_.actor?*state_.actor+1:0;image.words[33]=state_.input.mode;
    constexpr std::array<unsigned,8> indices{20,21,22,14,15,16,17,18};
    for(unsigned i=0;i<indices.size();++i)image.words[indices[i]]=state_.transient[i];
    Runtime runtime{state_,services,image};
    (void)pal4::ResetActorControlState(image,enabled,runtime);
    state_.enabled=image.words[0]!=0;
    for(unsigned i=0;i<indices.size();++i)state_.transient[i]=image.words[indices[i]];
    SyncOriginalInput();
    ++state_.reset_count;
}
void ActorController::ProcessInput(bool clear_vector,IControllerResetServices& services) {
    if(!Initialized())throw std::logic_error("controller input reset before initialization");
    auto& image=*original_;Runtime runtime{state_,services,image};
    if(clear_vector)runtime.ProcessInputAndClearVector(image);else runtime.ProcessInput(image);
    SyncOriginalInput();
}
} // namespace pal4::portable
