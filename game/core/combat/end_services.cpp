#include "core/combat/end_services.h"
#include "core/combat/system_owner.h"
#include "core/session/game_session.h"
#include "core/resources/game_path.h"
#include "media/media.h"
#include "core/resources/package.h"
#include "core/scene/world_state.h"
#include <fstream>
#include <stdexcept>

namespace pal4::portable {
namespace {
ChapterApplicationStates& RequireStates(ChapterHost& host){
    if(!host.application_states)throw std::logic_error("scene result requires application states");
    return *host.application_states;
}
class ReturnServices final : public IWorldCombatReturnServices {
    ChapterHost& host_;
    ChapterCombatSystemOwner& system_;
    std::uint32_t result_;
public:
    ReturnServices(ChapterHost& host,ChapterCombatSystemOwner& system,std::uint32_t result)
        :host_(host),system_(system),result_(result){}
    std::uint32_t CombatResult() override{return result_;}
    void SetMonsterPursuitStopped(bool value) override{SetChapterMonsterPursuitStopped(host_,value);}
    std::uint8_t CombatProperty519() override{return system_.ReadByte(system_.Token()+519u);}
    void EnableInvincibility(float seconds) override{RefreshChapterInvincibility(host_,seconds);}
    void LeaveRetainedStateMonsters() override{if(host_.monster_gameplay)host_.monster_gameplay->LeaveCombatStateMonsters();}
    void RestoreSceneMusic() override{
        std::ifstream input(ResolveOriginalPath(host_.game_data+"/script.cpk"),std::ios::binary);
        if(!input)throw std::runtime_error("scene music script package is missing");
        PackageReader package(input);const auto bytes=package.Read("music.csb");
        host_.game_media->RestoreSceneMusic(host_.arena->description.world,host_.arena->description.scene,host_.game_globals,bytes);
    }
};
}
ChapterCombatEndServices::ChapterCombatEndServices(ChapterHost& host,ChapterCombatSystemOwner& system)
    :host_(host),system_(system),states_(RequireStates(host)){states_.BindSceneResultConsumer(*this);}
ChapterCombatEndServices::~ChapterCombatEndServices(){states_.UnbindSceneResultConsumer(*this);}
void ChapterCombatEndServices::ConsumeCombatResult(const ChapterSceneResultSnapshot& snapshot){
    if(!host_.arena || !host_.game_media)
        throw std::logic_error("scene return arena or music owner is missing");
    ValidateCombatReturnMonsterOwner(bool(host_.monster_gameplay),host_.arena->monsters_verified_empty,
                                    host_.arena->catalog.monsters.empty());
    ReturnServices services(host_,system_,snapshot.result);
    WorldState::ApplyCombatReturn(services);
    if(host_.monster_gameplay)host_.monster_gameplay->ClearCombatStateMonsters();
}
}
