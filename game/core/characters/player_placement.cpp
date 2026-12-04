#include "core/characters/player_placement.h"
#include "core/scripting/script_player_position.h"
#include <algorithm>
#include <ostream>
#include <iomanip>
#include <stdexcept>
namespace pal4::portable {
namespace {[[noreturn]] void Missing(){throw std::logic_error("unbound NPC player placement service");}}
struct PlayerPlacement::Impl final:pal4::IScriptPlayerPositionRuntime {
    PlayerRoster& players;SceneMovement& movement;IPlayerPlacementServices& services;
    PlayerNotifications& notifications;
    INpcPlacement* npcs{};
    Point3 requested{};float above{},below{};unsigned calls{};
    std::int32_t requested_index{-1};
    bool floor_updated{},grid_updated{},completed{};
    std::string phase{"idle"};
    Impl(PlayerRoster& p,SceneMovement& m,IPlayerPlacementServices& s,PlayerNotifications& n):players(p),movement(m),services(s),notifications(n){}
    std::uint32_t CurrentHandle() const{return players.ActorIdentity(players.Leader());}
    std::uint32_t Index(std::uint32_t handle) const{
        const auto index=players.FindActorIdentity(handle);
        if(!index)throw std::logic_error("invalid placement player handle");
        return *index;
    }
    std::uint32_t PlayerManager() override{return 0x8000;}
    std::uint32_t CurrentPlayer(std::uint32_t manager) override {
        if(manager!=0x8000 || !players.Prepared())throw std::logic_error("placement player manager is unavailable");
        return CurrentHandle();
    }
    std::uint32_t PlayerByIndex(std::uint32_t manager,std::int32_t index) override{
        if(manager!=0x8000 || !players.Prepared())throw std::logic_error("placement player manager is unavailable");
        return index>=0&&index<4?players.ActorIdentity(static_cast<std::uint32_t>(index)):0;
    }
    void SetPosition(std::uint32_t actor,const pal4::PlayerPosition& position) override {
        const auto index=Index(actor);phase="position";players.SetPosition(index,{position.x,position.y,position.z});
        if(players.Slots()[index].auto_seek)services.FollowPlayer(index);
    }
    std::string_view ActorName(std::uint32_t actor) override{return players.Slots()[Index(actor)].name;}
    std::uint32_t NpcManager() override{if(!npcs)Missing();return 0x3000;}
    std::uint32_t NpcByName(std::uint32_t manager,std::string_view name) override {
        if(manager!=0x3000 || !npcs)Missing();
        return npcs->FindPlacementNpc(name);
    }
    void SetNpcPosition(std::uint32_t actor,const pal4::PlayerPosition& p,std::uint32_t mode) override {
        if(mode)throw std::logic_error("invalid NPC position mode");
        npcs->SetPlacementNpcPosition(actor,{p.x,p.y,p.z});
    }
    std::int32_t SetNpcAction(std::uint32_t actor,std::string_view action) override {
        return npcs->SetPlacementNpcAction(actor,action)?1:0;
    }
    float MovementProperty(std::uint32_t actor) override {
        if(actor!=CurrentHandle())throw std::logic_error("secondary placement cannot query leader movement");
        phase="radius";
        const auto sphere=ActorBindSphere(*players.Slots()[players.Leader()].actor);
        if(!sphere)throw std::logic_error("original actor bounds are missing from cache");
        return (*sphere)[3]*2.0f;
    }
    std::uint32_t MovementAdapter() override{return 0x20000;}
    void ValidateMovement(std::uint32_t adapter,std::uint32_t position) const {
        if(adapter!=0x20000 || position!=CurrentHandle()+172)throw std::logic_error("invalid placement movement handle");
    }
    void SelectAndUpdate(std::uint32_t adapter,std::uint32_t position,float first,float second,std::uint32_t mode) override {
        ValidateMovement(adapter,position);if(mode!=1)throw std::logic_error("invalid placement select mode");
        phase="movement";above=first;below=second;
        (void)movement.SelectAndUpdate(players.Slots()[players.Leader()].position,above,below);
    }
    bool CheckActive(std::uint32_t adapter,std::uint32_t position,float first,float second,std::uint32_t mode) override {
        ValidateMovement(adapter,position);if(mode)throw std::logic_error("invalid placement active mode");
        return movement.CheckActive(players.Slots()[players.Leader()].position,first,second);
    }
    void UpdateFloorColor() override {
        phase="floor_attributes";const auto hit=movement.LastHit();
        if(!hit)throw std::logic_error("placement lost active floor hit");
        services.UpdateFloorAttributes(movement.ActiveChild(),*hit);floor_updated=true;
    }
    void UpdateGrid(std::uint32_t position,std::uint32_t rotation) override {
        if(position!=CurrentHandle()+172 || rotation!=CurrentHandle()+160)throw std::logic_error("invalid placement grid handles");
        phase="grid";const auto& player=players.Slots()[players.Leader()];services.UpdateGrid(player.position,player.rotation);grid_updated=true;
    }
    void SetAction(std::uint32_t actor,std::string_view action) override {
        const auto index=Index(actor);phase="animation";players.SelectAction(index,action);services.SelectAnimation(index,action);
    }
    pal4::PlayerPositionWaitState* Allocate(std::uint32_t size) override {phase="wait";return notifications.Allocate(size);}
    std::uint32_t ScriptExecutor() override{return PlayerNotifications::executor;}
    void Construct(pal4::PlayerPositionWaitState& state,std::uint32_t mode,std::uint32_t queue) override{notifications.Construct(state,mode,queue);}
    void AssignName(pal4::PlayerPositionWaitState& state,std::string_view name) override{notifications.AssignName(state,name,1,pal4::ScriptPlayerPosition::kVtable);}
    void AddHandler(std::uint32_t queue,pal4::PlayerPositionWaitState* state) override{notifications.Add(queue,state);}
    std::uint32_t CleanupName() override{return 1;}
};
PlayerPlacement::PlayerPlacement(PlayerRoster& p,SceneMovement& m,IPlayerPlacementServices& s,PlayerNotifications& n):impl_(std::make_unique<Impl>(p,m,s,n)){}
PlayerPlacement::~PlayerPlacement()=default;
void PlayerPlacement::SetCurrent(Point3 position) {
    ++impl_->calls;impl_->requested=position;impl_->floor_updated=impl_->grid_updated=impl_->completed=false;
    impl_->requested_index=static_cast<std::int32_t>(impl_->players.Leader());
    pal4::ScriptPlayerPosition script(*impl_);(void)script.SetCurrent({position[0],position[1],position[2]});
    impl_->completed=true;impl_->phase="submitted";
}
void PlayerPlacement::Set(std::int32_t index,Point3 position) {
    ++impl_->calls;impl_->requested=position;impl_->floor_updated=impl_->grid_updated=impl_->completed=false;
    impl_->requested_index=index;
    pal4::ScriptPlayerPosition script(*impl_);(void)script.Set(index,{position[0],position[1],position[2]});
    impl_->completed=true;impl_->phase="submitted";
}
void PlayerPlacement::SetNpc(INpcPlacement& npcs,std::string_view name,Point3 position) {
    if(name.find('\0')!=std::string_view::npos)throw std::logic_error("embedded NUL in NPC name");
    impl_->npcs=&npcs;
    try {pal4::ScriptPlayerPosition script(*impl_);(void)script.SetNpc(name,{position[0],position[1],position[2]});}
    catch(...){impl_->npcs=nullptr;throw;}
    impl_->npcs=nullptr;
}
void PlayerPlacement::ProcessWaitHandlers(){impl_->notifications.Process();}
void PlayerPlacement::WriteReport(std::ostream& output) const {
    const auto& s=*impl_;const auto& player=s.players.Slots()[s.requested_index>=0&&s.requested_index<4?static_cast<std::uint32_t>(s.requested_index):s.players.Leader()];const auto hit=s.movement.LastHit();
    output<<std::setprecision(9)<<"{\"calls\":"<<s.calls<<",\"phase\":\""<<s.phase<<"\",\"completed\":"<<(s.completed?"true":"false")
        <<",\"player\":"<<s.requested_index
        <<",\"above\":"<<s.above<<",\"below\":"<<s.below<<",\"active_child\":"<<s.movement.ActiveChild()
        <<",\"floor_updated\":"<<(s.floor_updated?"true":"false")<<",\"grid_updated\":"<<(s.grid_updated?"true":"false")
        <<",\"waits\":"<<s.notifications.Count(1)<<",\"requested\":["<<s.requested[0]<<','<<s.requested[1]<<','<<s.requested[2]
        <<"],\"position\":["<<player.position[0]<<','<<player.position[1]<<','<<player.position[2]<<"],\"rotation\":["<<player.rotation[0]<<','<<player.rotation[1]<<','<<player.rotation[2]<<"],\"floor\":";
    if(hit)output<<"{\"y\":"<<hit->position[1]<<",\"triangle\":"<<hit->triangle<<'}';else output<<"null";
    output<<'}';if(!output)throw std::runtime_error("cannot write player placement report");
}
}
