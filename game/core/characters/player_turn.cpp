#include "core/characters/player_turn.h"
#include "core/characters/player_notifications.h"
#include "core/characters/player_placement.h"
#include "core/scripting/script_player_turn.h"
#include "core/math/game_vector_math.h"
#include "core/math/angle_conversion.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {
namespace {[[noreturn]] void Missing(){throw std::logic_error("player turn NPC/object facing endpoint is not bound");}}
struct PlayerTurns::Impl final:pal4::IScriptPlayerTurnRuntime {
    struct Handler {pal4::PlayerTurnWaitState state{};ScriptToken token;std::string name;bool blocking{},closed{};float wall_time{};};
    PlayerRoster& players;PlayerActions& actions;
    INpcPlacement* npcs{};
    std::optional<std::array<float,3>> object_position;
    static constexpr unsigned object_manager=0x4000u,object_target=0x40000000u;
    static constexpr unsigned npc_tag=0x80000000u;
    bool IsNpc(unsigned actor) const{return (actor&npc_tag)!=0;}
    unsigned Npc(unsigned actor) const{if(!npcs || !IsNpc(actor))Missing();return actor&~npc_tag;}
    std::unique_ptr<Handler> pending;std::vector<std::unique_ptr<Handler>> handlers;
    std::vector<PlayerTurnCompletion> completions;ScriptToken request_token{};
    unsigned calls{},completed{},blocking_completed{},index{};float target{},last_elapsed{},last_duration{},last_start{},last_delta{},last_wall{};bool wait{};
    Impl(PlayerRoster& p,PlayerActions& a):players(p),actions(a){}
    unsigned Index(unsigned actor) const {
        const auto actor_index=players.FindActorIdentity(actor);
        if(!actor_index)throw std::logic_error("invalid turn actor handle");
        return *actor_index;
    }
    unsigned PlayerManager() override{return 0x8000;}
    unsigned PlayerByIndex(unsigned manager,int i) override{if(manager!=0x8000)throw std::logic_error("invalid turn manager");return players.Prepared() && i>=0 && i<4?players.ActorIdentity(static_cast<unsigned>(i)):0;}
    unsigned CurrentPlayer(unsigned manager) override{return PlayerByIndex(manager,static_cast<int>(players.Leader()));}
    int CurrentPlayerIndex(unsigned manager) override{if(manager!=0x8000)throw std::logic_error("invalid turn manager");return static_cast<int>(players.Leader());}
    unsigned ObjectManager() override{return object_manager;}
    unsigned ObjectByName(unsigned manager,std::string_view) override{
        if(manager!=object_manager)throw std::logic_error("invalid turn object manager");
        return object_position?object_target:0u;
    }
    unsigned NpcManager() override{if(!npcs)Missing();return 0x3000;}
    unsigned NpcByName(unsigned manager,std::string_view name) override{if(manager!=0x3000 || !npcs)Missing();const auto npc=npcs->FindPlacementNpc(name);return npc?npc|npc_tag:0;}
    unsigned NpcInfoByName(unsigned manager,std::string_view name) override{
        // SceneNpcs keeps a one-to-one mapping between the actor handle and
        // its original scene catalog entry.
        return NpcByName(manager,name);
    }
    float BaselineYaw(unsigned info) override{return npcs->PlacementNpcBaselineYaw(Npc(info));}
    pal4::PlayerTurnVector ReadPosition(unsigned actor) override{
        const auto p=actor==object_target?object_position.value():
            IsNpc(actor)?npcs->PlacementNpcPosition(Npc(actor)):players.Slots()[Index(actor)].position;
        return {p[0],p[1],p[2]};
    }
    static const pal4::GameMathTables& TurnMath(){static const auto value=[] {pal4::GameMathTables t;t.InitializeConstants();(void)t.CalculateSquareRootTable();return t;}();return value;}
    void ClampFacingVector(pal4::PlayerTurnVector& v) override{pal4::GameVector3 p{v.x,v.y,v.z};pal4::GameVectorMath::NormalizeAndClamp(p,TurnMath());v={p[0],p[1],p[2]};}
    float FacingAngleDegrees(const pal4::PlayerTurnVector& v) override{struct Math final:pal4::IAngleConversionRuntime{double AngleFromCosine(float c) override{return TurnMath().ApproximateArccosine(c);}} math;return static_cast<float>(pal4::AngleConversion::ConvertToDegrees({v.x,v.y,v.z},math));}
    pal4::PlayerTurnWaitState* Allocate(unsigned size) override {
        if(pending || size!=sizeof(pal4::PlayerTurnWaitState))throw std::logic_error("invalid turn allocation");
        pending=std::make_unique<Handler>();pending->token=request_token;return &pending->state;
    }
    unsigned ScriptExecutor() override{return PlayerNotifications::executor;}
    void Require(const pal4::PlayerTurnWaitState& s) const{if(!pending || &pending->state!=&s)throw std::logic_error("invalid pending turn");}
    void Construct(pal4::PlayerTurnWaitState& s,std::uint8_t mode,unsigned queue) override{Require(s);if(mode>1 || queue!=PlayerNotifications::queue)throw std::logic_error("invalid turn queue");pending->blocking=mode!=0;}
    void Flush(pal4::PlayerTurnWaitState& s) override{Require(s);}
    bool AllocateText(pal4::PlayerTurnWaitState& s,unsigned) override{Require(s);return true;}
    void AssignName(pal4::PlayerTurnWaitState& s,std::string_view name) override{Require(s);pending->name=name;}
    float ReadYaw(unsigned actor) override{return IsNpc(actor)?npcs->PlacementNpcRotation(Npc(actor))[1]:players.Slots()[Index(actor)].rotation[1];}
    float ReadX(unsigned actor) override{return IsNpc(actor)?npcs->PlacementNpcRotation(Npc(actor))[0]:players.Slots()[Index(actor)].rotation[0];}
    float ReadZ(unsigned actor) override{return IsNpc(actor)?npcs->PlacementNpcRotation(Npc(actor))[2]:players.Slots()[Index(actor)].rotation[2];}
    void SetRotation(unsigned actor,float x,float yaw,float z,unsigned mode) override{if(mode)throw std::logic_error("invalid turn rotation mode");if(IsNpc(actor))npcs->SetPlacementNpcRotation(Npc(actor),{x,yaw,z});else players.SetRotation(Index(actor),{x,yaw,z});}
    int SetAction(unsigned actor,std::string_view action) override{return IsNpc(actor)?npcs->SetPlacementNpcAction(Npc(actor),action):actions.SelectTaskAction(Index(actor),action);}
    int SetTimedAction(unsigned actor,std::string_view action,float blend) override{return IsNpc(actor)?npcs->SetPlacementNpcTimedAction(Npc(actor),action,blend):actions.SelectTaskAction(Index(actor),action,blend);}
    void CleanupWeaponEffects(unsigned actor) override{if(IsNpc(actor))npcs->CleanupPlacementNpcWeaponEffects(Npc(actor));else actions.CleanupTaskWeaponEffects(Index(actor));}
    void Close(pal4::PlayerTurnWaitState& s) override{
        if(pending && &pending->state==&s){pending->closed=true;return;}
        for(auto& h:handlers)if(&h->state==&s){h->closed=true;return;}
        throw std::logic_error("turn close outside queue");
    }
    void AddHandler(unsigned queue,pal4::PlayerTurnWaitState* s) override{
        if(!s)throw std::logic_error("null turn handler");
        Require(*s);
        if(queue!=PlayerNotifications::queue || s->vtable_address!=pal4::ScriptPlayerTurn::kVtable || s->phase!=2)throw std::logic_error("invalid turn notification");
        // 同名转向保留最新请求；跨处理器的完整运动队列仍需接入。
        for(const auto& h:handlers)if(h->name==pending->name && h->blocking)completions.push_back({h->token,"player turn replaced"});
        std::erase_if(handlers,[&](const auto& h){return h->name==pending->name;});handlers.push_back(std::move(pending));
    }
    unsigned CleanupName() override{return 0;}
};
PlayerTurns::PlayerTurns(PlayerRoster& p,PlayerActions& a):impl_(std::make_unique<Impl>(p,a)){}
PlayerTurns::~PlayerTurns()=default;
void PlayerTurns::RetireNpc(std::uint32_t handle){
    auto& s=*impl_;const auto actor=handle|Impl::npc_tag;
    for(const auto& h:s.handlers)if(h->state.actor==actor && h->blocking && !h->closed)throw std::logic_error("NPC deletion conflicts with blocking turn");
    std::erase_if(s.handlers,[&](const auto& h){return h->state.actor==actor;});
}
void PlayerTurns::BindNpcs(INpcPlacement* npcs){
    if(impl_->npcs!=npcs && std::any_of(impl_->handlers.begin(),impl_->handlers.end(),[&](const auto& h){return impl_->IsNpc(h->state.actor);}))throw std::logic_error("NPC turn still active during scene replacement");
    impl_->npcs=npcs;
}
ScriptResponse PlayerTurns::FaceNpcToNpc(ScriptToken token,std::string_view source,std::string_view target,bool wait){
    if(source.find('\0')!=std::string_view::npos || target.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;++s.calls;s.index=4;s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();(void)pal4::ScriptPlayerTurn(s).FaceNpcToNpc(source,target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::FaceNpcToCurrent(ScriptToken token,std::string_view source,bool wait){
    if(source.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;++s.calls;s.index=4;s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();(void)pal4::ScriptPlayerTurn(s).FaceNpcToCurrent(source,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::FaceNpcToPlayer(ScriptToken token,std::string_view source,std::int32_t target,bool wait){
    if(source.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;++s.calls;s.index=4;s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();
    (void)pal4::ScriptPlayerTurn(s).FaceNpcToPlayer(source,target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::FaceCurrentToNpc(ScriptToken token,std::string_view target,bool wait){
    if(target.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;
    ++s.calls;s.index=s.players.Leader();s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();
    (void)pal4::ScriptPlayerTurn(s).FaceCurrentToNpc(target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::FaceCurrentToObject(ScriptToken token,std::string_view target,
                                               std::optional<std::array<float,3>> position,bool wait){
    auto& s=*impl_;
    ++s.calls;s.index=s.players.Leader();s.wait=wait;s.request_token=token;
    s.object_position=position;
    struct Reset {decltype(s.object_position)& value;~Reset(){value.reset();}} reset{s.object_position};
    const auto before=s.handlers.size();
    (void)pal4::ScriptPlayerTurn(s).FaceCurrentToObject(target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
bool PlayerTurns::Cancel(ScriptToken token){
    auto& s=*impl_;
    const auto handler=std::find_if(s.handlers.begin(),s.handlers.end(),[&](const auto& value){
        return value->blocking && value->token==token;
    });
    if(handler!=s.handlers.end()){
        if(!(*handler)->closed)pal4::ScriptPlayerTurn(s).Finish((*handler)->state);
        s.handlers.erase(handler);
        return true;
    }
    return std::erase_if(s.completions,[&](const auto& completion){return completion.token==token;})!=0;
}
ScriptResponse PlayerTurns::ResetNpcDirection(ScriptToken token,std::string_view name){
    if(name.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;
    ++s.calls;s.index=4;s.wait=true;s.request_token=token;
    const auto before=s.handlers.size();
    (void)pal4::ScriptPlayerTurn(s).ResetNpcDirection(name);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created};
}
ScriptResponse PlayerTurns::StartNpc(ScriptToken token,std::string_view name,float target,bool wait){
    if(!std::isfinite(target))throw std::invalid_argument("non-finite turn angle");
    if(name.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;++s.calls;s.index=4;s.target=target;s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();(void)pal4::ScriptPlayerTurn(s).StartNpc(name,target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::Start(ScriptToken token,std::int32_t index,float target,bool wait){
    if(!std::isfinite(target))throw std::invalid_argument("non-finite turn angle");
    auto& s=*impl_;++s.calls;s.index=index<0?4:static_cast<unsigned>(index);s.target=target;s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();(void)pal4::ScriptPlayerTurn(s).Start(index,target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::FacePlayer(ScriptToken token,std::int32_t source,std::int32_t target,bool wait){
    auto& s=*impl_;
    ++s.calls;s.index=source<0?4:static_cast<unsigned>(source);s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();
    (void)pal4::ScriptPlayerTurn(s).FacePlayer(source,target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
ScriptResponse PlayerTurns::FacePlayerToNpc(ScriptToken token,std::int32_t source,std::string_view target,bool wait){
    if(target.find('\0')!=std::string_view::npos)throw std::invalid_argument("embedded NUL in NPC name");
    auto& s=*impl_;++s.calls;s.index=source<0?4:static_cast<unsigned>(source);s.wait=wait;s.request_token=token;
    const auto before=s.handlers.size();
    (void)pal4::ScriptPlayerTurn(s).FaceNpc(source,target,wait?1:0);
    const bool created=s.handlers.size()>before || (!s.handlers.empty() && s.handlers.back()->token==token);
    return {{},created && wait};
}
std::vector<PlayerTurnCompletion> PlayerTurns::Advance(float elapsed){
    if(!std::isfinite(elapsed) || elapsed<0)throw std::invalid_argument("invalid turn elapsed");
    auto& s=*impl_;pal4::ScriptPlayerTurn turn(s);
    for(auto& h:s.handlers){
        h->wall_time+=elapsed;if(!h->closed)turn.Update(h->state,elapsed);
        s.last_elapsed=h->state.elapsed;s.last_duration=h->state.duration;s.last_start=h->state.start_yaw;s.last_delta=h->state.delta;s.last_wall=h->wall_time;
        if(h->closed){++s.completed;if(h->blocking){++s.blocking_completed;s.completions.push_back({h->token,{}});}}
    }
    std::erase_if(s.handlers,[](const auto& h){return h->closed;});auto result=std::move(s.completions);s.completions.clear();return result;
}
void PlayerTurns::WriteReport(std::ostream& out) const{
    const auto& s=*impl_;out<<std::setprecision(9)<<"{\"calls\":"<<s.calls<<",\"completed\":"<<s.completed<<",\"blocking_completed\":"<<s.blocking_completed<<",\"active\":"<<s.handlers.size()
        <<",\"player\":"<<s.index<<",\"target\":"<<s.target<<",\"wait\":"<<(s.wait?"true":"false")<<",\"wall_time\":"<<s.last_wall
        <<",\"elapsed\":"<<s.last_elapsed<<",\"duration\":"<<s.last_duration<<",\"start_yaw\":"<<s.last_start<<",\"delta\":"<<s.last_delta<<",\"yaw\":"<<(s.index<4?s.players.Slots()[s.index].rotation[1]:0)<<'}';
}
}
