#include "core/session/controller_motion.h"
#include "core/session/game_session.h"
#include "core/characters/actor_control_motion.h"
#include "core/math/game_vector_math.h"
#include "core/characters/pal_actor_control_actions.h"
#include <bit>
#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool valid,const char* message){if(!valid)throw std::logic_error(message);}
std::array<std::uint32_t,3> Bits(Point3 p){return {std::bit_cast<std::uint32_t>(p[0]),std::bit_cast<std::uint32_t>(p[1]),std::bit_cast<std::uint32_t>(p[2])};}
constexpr std::uint32_t arena=0x10000,ui=0x20000,monsters=0x30000,control=0x40000;
}
struct ChapterControllerMotion::Runtime final:pal4::IActorControlMotionRuntime {
    ChapterHost& host;IChapterControllerMotionMath& math;std::uint32_t actor,index;
    Runtime(ChapterHost& h,IChapterControllerMotionMath& m):host(h),math(m),actor(h.controller.OriginalState().words[1]),index(actor-1){
        Require(actor && actor<=4 && h.players.Prepared() && h.controller.State().actor==index && h.player_walks && h.player_actions && h.ready_input,
            "controller motion scene owners unavailable");
    }
    void CheckActor(std::uint32_t value,std::uint32_t offset=0) const {Require(value==actor+offset,"controller motion actor mismatch");}
    std::uint32_t FreeAddress(pal4::ActorControlMotionState*) override{throw std::logic_error("controller motion is not heap-owned");}
    std::uint32_t ReadDword(std::uint32_t address) override {
        if(address==arena+404)return arena;
        if(address>=actor+160 && address<=actor+168 && (address-actor-160)%4==0)
            return std::bit_cast<std::uint32_t>(host.players.Slots()[index].rotation[(address-actor-160)/4]);
        if(address>=actor+172 && address<=actor+180 && (address-actor-172)%4==0)
            return std::bit_cast<std::uint32_t>(host.players.Slots()[index].position[(address-actor-172)/4]);
        throw std::logic_error("unsupported controller motion read");
    }
    pal4::MotionVector ConvertPosition(const std::array<std::uint32_t,3>& p) override{return {std::bit_cast<float>(p[0]),std::bit_cast<float>(p[1]),std::bit_cast<float>(p[2])};}
    bool PositionsDiffer(const pal4::MotionVector& a,const pal4::MotionVector& b) override{return a!=b;}
    std::uint32_t GameArenaManager() override{return arena;}
    std::uint32_t CollisionProbe(std::uint32_t a,const pal4::MotionVector& target) override{Require(a==arena,"controller arena mismatch");return host.player_walks->ControllerTargetFace(target);}
    bool TryMove(std::uint32_t collision,const pal4::MotionVector& from,const pal4::MotionVector& target,std::uint32_t face,std::uint32_t mode) override {
        CheckActor(collision,1380);Require(mode==0,"controller motion path mode");return host.player_walks->RequestControllerPath(index,from,target,face);
    }
    void SetMovementSpeed(std::uint32_t collision,std::uint32_t bits) override{CheckActor(collision,1380);host.player_walks->SetControllerPathSpeed(index,std::bit_cast<float>(bits));}
    void SetMovementTarget(std::uint32_t collision,const pal4::MotionVector& value) override{CheckActor(collision,1380);host.player_walks->AddControllerPathVelocity(index,value);}
    void ActorCommand(std::uint32_t component,const char* command) override {
        CheckActor(component,368);Require(host.player_actions->SelectTaskAction(index,command),"controller motion animation unavailable");SelectGameAnimation(host,index,command);
    }
    bool CollisionBlocked(std::uint32_t collision) override{CheckActor(collision,1380);return host.player_walks->ControllerPathActive(index);}
    void SnapActorPosition(std::uint32_t value,const pal4::MotionVector& rotation,std::uint32_t mode) override{CheckActor(value);Require(mode==0,"controller rotation mode");host.players.SetRotation(index,rotation);}
    float VectorMagnitude(const pal4::MotionVector& delta) override{return static_cast<float>(pal4::GameVectorMath::ApproximateMagnitude(delta));}
    std::uint32_t InitializeActorControl() override{return control;}
    void ResetActorControl(std::uint32_t value) override{Require(value==control,"controller motion reset mismatch");(void)pal4::PalActorControlActions::ClearTargets(*host.controller.original_);}
    std::uint32_t UiFrameManager() override{return ui;}
    void ProcessUiEvents(std::uint32_t manager,std::uint32_t mode) override{Require(manager==ui && mode<=1,"controller motion UI event mismatch");host.scene_ui.ShowScene(mode!=0);}
    std::uint32_t MonsterManager() override{return monsters;}
    void ClearMonsterFlags(std::uint32_t manager) override{Require(manager==monsters,"controller monster owner mismatch");SetChapterMonsterPursuitStopped(host,false);}
    void UpdateActorPosition(std::uint32_t value,const pal4::MotionVector& position) override{CheckActor(value);host.players.SetPosition(index,position);}
    void NormalizeDirection(pal4::MotionVector& direction) override{
        math.NormalizeRwVector(direction);
    }
    std::uint32_t SetMonsterFlags(std::uint32_t manager) override{Require(manager==monsters,"controller monster owner mismatch");SetChapterMonsterPursuitStopped(host,true);return 0;}
};
ChapterControllerMotion::ChapterControllerMotion(ChapterHost& host,IChapterControllerMotionMath& math):host_(host),math_(math){}
void ChapterControllerMotion::BeginClimb(Point3 near_end,Point3 far_end,float heading,std::uint32_t side){
    for(float value:near_end)Require(std::isfinite(value),"invalid climb endpoint");
    for(float value:far_end)Require(std::isfinite(value),"invalid climb endpoint");
    Require(std::isfinite(heading) && side<=1,"invalid climb heading or side");Runtime runtime(host_,math_);
    (void)pal4::PalActorControlActions::BeginMotion(*host_.controller.original_,0,Bits(near_end),Bits(far_end),std::bit_cast<std::uint32_t>(heading),side,runtime);
}
bool ChapterControllerMotion::Advance(float elapsed){
    Require(std::isfinite(elapsed) && elapsed>=0,"invalid controller motion elapsed");Runtime runtime(host_,math_);auto& state=*host_.controller.original_;
    Require(state.words[183]==165u*4,"controller motion selection mismatch");std::array<std::uint32_t,18> words;
    std::copy_n(state.words.begin()+165,18,words.begin());auto motion=std::bit_cast<pal4::ActorControlMotionState>(words);
    const auto store=[&]{words=std::bit_cast<std::array<std::uint32_t,18>>(motion);std::copy(words.begin(),words.end(),state.words.begin()+165);};
    try{const auto active=pal4::ActorControlMotion::Update(motion,runtime.actor,elapsed,runtime);store();return active!=0;}
    catch(...){store();throw;}
}
}
