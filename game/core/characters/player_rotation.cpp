#include "core/characters/player_rotation.h"
#include "core/characters/player_placement.h"
#include "core/scripting/script_player_rotation.h"
#include <cmath>
#include <iomanip>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {

struct PlayerRotation::Impl final:pal4::IScriptPlayerRotationRuntime {
    PlayerRoster& players;PlayerNotifications& notifications;
    INpcPlacement* npcs{};
    static constexpr std::uint32_t npc_manager=0x3000u;
    static constexpr std::uint32_t npc_tag=0x80000000u;
    unsigned calls{};float requested{};bool completed{};std::int32_t last_index{};
    Impl(PlayerRoster& p,PlayerNotifications& n):players(p),notifications(n){}
    std::uint32_t Handle() const{return players.ActorIdentity(players.Leader());}
    std::uint32_t Index(std::uint32_t actor)const{
        const auto index=players.FindActorIdentity(actor);
        if(!players.Prepared()||!index)throw std::logic_error("invalid rotation player handle");
        return *index;
    }
    std::uint32_t PlayerManager() override{return 0x8000;}
    std::uint32_t CurrentPlayer(std::uint32_t manager) override {
        if(manager!=0x8000 || !players.Prepared())throw std::logic_error("rotation player manager is unavailable");
        return Handle();
    }
    std::uint32_t PlayerByIndex(std::uint32_t manager,std::int32_t index) override{
        if(manager!=0x8000||!players.Prepared())throw std::logic_error("rotation player manager is unavailable");
        return index>=0&&index<4?players.ActorIdentity(static_cast<std::uint32_t>(index)):0;
    }
    std::uint32_t NpcManager() override{
        if(!npcs)throw std::logic_error("NPC rotation requires an active arena");
        return npc_manager;
    }
    std::uint32_t NpcByName(std::uint32_t manager,std::string_view name) override{
        if(manager!=NpcManager())throw std::invalid_argument("foreign NPC rotation manager");
        const auto actor=npcs->FindPlacementNpc(name);
        return actor?actor|npc_tag:0u;
    }
    Point3 Rotation(std::uint32_t actor) const {
        if(actor&npc_tag)return npcs->PlacementNpcRotation(actor&~npc_tag);
        return players.Slots()[Index(actor)].rotation;
    }
    std::string_view ActorName(std::uint32_t actor) override{return players.Slots()[Index(actor)].name;}
    float ReadX(std::uint32_t actor) override{return Rotation(actor)[0];}
    float ReadZ(std::uint32_t actor) override{return Rotation(actor)[2];}
    void SetRotation(std::uint32_t actor,const pal4::PlayerRotation& rotation,std::uint32_t mode) override {
        if(mode)throw std::logic_error("invalid player rotation mode");
        const Point3 angles{rotation.x,rotation.yaw,rotation.z};
        if(actor&npc_tag)npcs->SetPlacementNpcRotation(actor&~npc_tag,angles);
        else players.SetRotation(Index(actor),angles);
    }
    pal4::PlayerRotationWaitState* Allocate(std::uint32_t size) override{return notifications.Allocate(size);}
    std::uint32_t ScriptExecutor() override{return PlayerNotifications::executor;}
    void Construct(pal4::PlayerRotationWaitState& state,std::uint32_t mode,std::uint32_t queue) override{notifications.Construct(state,mode,queue);}
    bool AllocateText(pal4::PlayerRotationWaitState& state,std::uint32_t size) override{return notifications.AllocateText(state,size);}
    void AssignName(pal4::PlayerRotationWaitState& state,std::string_view name) override{notifications.AssignName(state,name,2,pal4::ScriptPlayerRotation::kVtable);}
    void Close(pal4::PlayerRotationWaitState& state) override{notifications.Close(state);}
    void AddHandler(std::uint32_t queue,pal4::PlayerRotationWaitState* state) override{notifications.Add(queue,state);}
    std::uint32_t CleanupName() override{return 1;}
};
PlayerRotation::PlayerRotation(PlayerRoster& p,PlayerNotifications& n):impl_(std::make_unique<Impl>(p,n)){}
PlayerRotation::~PlayerRotation()=default;
void PlayerRotation::SetCurrentAngle(float angle) {
    if(!std::isfinite(angle))throw std::invalid_argument("non-finite player angle");
    ++impl_->calls;impl_->requested=angle;impl_->completed=false;impl_->last_index=static_cast<std::int32_t>(impl_->players.Leader());
    pal4::ScriptPlayerRotation script(*impl_);(void)script.SetCurrentAngle(angle);impl_->completed=true;
}
void PlayerRotation::SetAngle(std::int32_t index,float angle){
    if(!std::isfinite(angle))throw std::invalid_argument("non-finite player angle");
    ++impl_->calls;impl_->requested=angle;impl_->completed=false;impl_->last_index=index;
    pal4::ScriptPlayerRotation script(*impl_);(void)script.SetAngle(index,angle);impl_->completed=true;
}
void PlayerRotation::SetNpcAngle(INpcPlacement& npcs,std::string_view name,float angle){
    if(!std::isfinite(angle) || name.find('\0')!=name.npos)
        throw std::invalid_argument("invalid NPC angle or name");
    if(impl_->npcs)throw std::logic_error("NPC rotation reentered");
    impl_->npcs=&npcs;
    struct Reset{INpcPlacement*& owner;~Reset(){owner=nullptr;}} reset{impl_->npcs};
    pal4::ScriptPlayerRotation script(*impl_);
    (void)script.SetNpcAngle(name,angle);
}
void PlayerRotation::WriteReport(std::ostream& output) const {
    const auto& s=*impl_;
    output<<std::setprecision(9)<<"{\"calls\":"<<s.calls<<",\"requested\":"<<s.requested<<",\"completed\":"<<(s.completed?"true":"false")
        <<",\"index\":"<<s.last_index<<",\"rotation\":";
    if(s.last_index>=0&&s.last_index<4){const auto& player=s.players.Slots()[static_cast<std::uint32_t>(s.last_index)];output<<'['<<player.rotation[0]<<','<<player.rotation[1]<<','<<player.rotation[2]<<']';}
    else output<<"null";
    output<<",\"waits\":"<<s.notifications.Count(2)<<'}';
}
}
