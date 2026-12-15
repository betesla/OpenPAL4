#include "core/characters/npc_flight.h"

#include "core/math/float_interpolator.h"
#include "core/math/game_vector_math.h"
#include "core/scene/scene_npcs.h"
#include "core/scripting/script_npc_fly_move.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
const GameMathTables& FlightMath(){
    static const auto tables=[]{
        GameMathTables value;
        value.InitializeConstants();
        (void)value.CalculateSquareRootTable();
        return value;
    }();
    return tables;
}
}

struct NpcFlights::Impl final : IScriptNpcFlyRuntime {
    static constexpr std::uint32_t manager=0x1000u,executor=0x2000u;
    static constexpr std::uint32_t queue=executor+ScriptNpcFlyMove::kQueueOffset;
    struct Handler {
        NpcFlyWaitState state{};
        ScriptToken token;
        bool blocking{},closed{};
    };
    SceneNpcs& npcs;
    std::vector<Handler> handlers;
    Handler* current{};

    explicit Impl(SceneNpcs& owner):npcs(owner){}
    struct Scope {
        Impl& owner;
        Scope(Impl& owner,Handler& handler):owner(owner){
            if(owner.current)throw std::logic_error("NPC flight reentered");
            owner.current=&handler;
        }
        ~Scope(){owner.current=nullptr;}
    };

    void Check(const NpcFlyWaitState& state) const {
        if(!current || &current->state!=&state)throw std::logic_error("foreign NPC flight wait");
    }
    std::uint32_t NpcManager() override{return manager;}
    std::uint32_t FindNpc(std::uint32_t owner,std::string_view name) override{
        if(owner!=manager)throw std::invalid_argument("foreign NPC flight manager");
        return npcs.FindPlacementNpc(name);
    }
    void SetAnimation(std::uint32_t npc,std::string_view action) override{(void)npcs.SetPlacementNpcAction(npc,action);}
    void SetAnimationFlag(std::uint32_t npc,std::uint32_t flag) override{npcs.SetPlacementNpcRestartFlag(npc,flag);}
    NpcFlyVector ReadPosition(std::uint32_t npc) override{return npcs.PlacementNpcPosition(npc);}
    NpcFlyWaitState* AllocateWait(std::uint32_t size) override{
        if(size!=sizeof(NpcFlyWaitState) || !current)throw std::logic_error("invalid NPC flight allocation");
        return &current->state;
    }
    std::uint32_t ScriptExecutor() override{return executor;}
    void ConstructWait(NpcFlyWaitState& state,std::uint8_t mode,std::uint32_t target) override{
        Check(state);
        if(target!=queue || mode>1u)throw std::invalid_argument("invalid NPC flight wait mode");
        current->blocking=mode!=0u;
    }
    // Original flight handlers have marker -1: their descriptive name does not de-duplicate them.
    void AssignName(NpcFlyWaitState& state,std::string_view) override{Check(state);}
    float DistanceFromVector(const NpcFlyVector& vector) override{
        return static_cast<float>(GameVectorMath::ApproximateMagnitude(vector,FlightMath()));
    }
    void ClampFacingVector(NpcFlyVector& vector) override{GameVectorMath::NormalizeAndClamp(vector,FlightMath());}
    float AngleFromZ(float normalized_z) override{return static_cast<float>(FlightMath().ApproximateArccosine(normalized_z));}
    void SetRotation(std::uint32_t npc,const NpcFlyVector& rotation,std::uint32_t mode) override{
        if(mode)throw std::invalid_argument("invalid NPC flight rotation mode");
        npcs.SetPlacementNpcRotation(npc,rotation);
    }
    void FlushWait(NpcFlyWaitState& state) override{Check(state);}
    void AddHandler(std::uint32_t target,NpcFlyWaitState* state) override{
        if(target!=queue || !state)throw std::logic_error("invalid NPC flight registration");
        Check(*state);
        handlers.push_back(*current);
    }
    std::uint32_t CleanupName() override{return 0u;}
    float Interpolate(float start,float end,float ratio) override{
        struct Linear final : IFloatInterpolationRuntime {
            double CosineApproximation(float) override{throw std::logic_error("NPC flight uses linear interpolation");}
        } math;
        return static_cast<float>(FloatInterpolator::Interpolate(start,end,ratio,0,math));
    }
    void SetPosition(std::uint32_t npc,const NpcFlyVector& position) override{npcs.SetPlacementNpcPosition(npc,position);}
    void CloseWait(NpcFlyWaitState& state) override{Check(state);current->closed=true;}
    std::int32_t SetIdleAction(std::uint32_t npc,std::string_view action) override{return npcs.SetPlacementNpcAction(npc,action)?1:0;}
};

NpcFlights::NpcFlights(SceneNpcs& npcs):impl_(std::make_unique<Impl>(npcs)){}
NpcFlights::~NpcFlights()=default;
ScriptResponse NpcFlights::Start(ScriptToken token,std::string_view npc,std::array<float,3> target,bool wait){
    if(npc.find('\0')!=std::string_view::npos)throw std::invalid_argument("NUL in NPC flight name");
    for(float axis:target)if(!std::isfinite(axis))throw std::invalid_argument("non-finite NPC flight destination");
    auto& p=*impl_;
    Impl::Handler handler{};
    handler.token=token;
    Impl::Scope scope(p,handler);
    const auto before=p.handlers.size();
    (void)ScriptNpcFlyMove(p).Create(npc,target,wait?1u:0u);
    return {{},wait && p.handlers.size()!=before};
}

std::vector<ScriptToken> NpcFlights::Advance(double elapsed){
    if(!std::isfinite(elapsed) || elapsed<0.)throw std::invalid_argument("invalid NPC flight elapsed time");
    auto& p=*impl_;
    std::vector<ScriptToken> done;
    for(auto& handler:p.handlers){
        Impl::Scope scope(p,handler);
        ScriptNpcFlyMove(p).Update(handler.state,elapsed);
        // Normal native dispatch deletes a closed handler without invoking Finish.
        if(handler.closed && handler.blocking)done.push_back(handler.token);
    }
    std::erase_if(p.handlers,[](const auto& handler){return handler.closed;});
    return done;
}

void NpcFlights::RetireNpc(std::uint32_t actor){
    auto& p=*impl_;
    for(const auto& h:p.handlers)if(h.state.npc==actor && h.blocking && !h.closed)throw std::logic_error("NPC deletion conflicts with blocking flight");
    std::erase_if(p.handlers,[&](const auto& h){return h.state.npc==actor;});
}

bool NpcFlights::Cancel(ScriptToken token){
    auto& p=*impl_;
    const auto target=std::find_if(p.handlers.begin(),p.handlers.end(),[&](const auto& handler){
        return handler.blocking && handler.token==token;
    });
    if(target==p.handlers.end())return false;
    {
        Impl::Scope scope(p,*target);
        (void)ScriptNpcFlyMove(p).Finish(target->state);
    }
    p.handlers.erase(target);
    return true;
}
}
