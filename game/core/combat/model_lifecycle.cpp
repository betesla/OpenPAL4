#include "core/combat/model_lifecycle.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_scene_render.h"
#include <stdexcept>

namespace pal4::portable {
namespace {
void RequirePlayback(const ActorPlayback& playback){
    if(!playback.PoseConsumerRequired() || playback.PoseConsumerDetached())
        throw std::logic_error("Combat model lifecycle requires its live native pose consumer");
}
}
ChapterCombatModelLifecycle::ChapterCombatModelLifecycle(ChapterCombatSystemOwner& system,CombatSceneRender& render)
    :system_(system),render_(render){}
bool ChapterCombatModelLifecycle::CombatInactive()const{return system_.Frame().inactive!=0;}
void ChapterCombatModelLifecycle::InitializeFrame(Actor& actor,ActorPlayback& playback){
    RequirePlayback(playback);render_.InitializeModelFrame(actor);
}
void ChapterCombatModelLifecycle::DisableCamera(Actor& actor,ActorPlayback& playback){
    // The child owns and has already disabled its camera before this callback.
    RequirePlayback(playback);render_.ValidateModel(actor);
}
void ChapterCombatModelLifecycle::Deactivate(Actor& actor,ActorPlayback& playback,std::uint32_t){
    // Pool and Player cache detach the scene and deactivate hand owners first.
    RequirePlayback(playback);render_.ValidateModelDetached(actor);
}
Matrix ChapterCombatModelLifecycle::SetScale(Actor& actor,std::array<float,3> value){return render_.SetModelScale(actor,value);}
ActorRenderer& ChapterCombatModelLifecycle::Renderer(Actor& actor){return render_.ModelRenderer(actor);}
}
