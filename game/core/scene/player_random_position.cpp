#include "core/scene/player_random_position.h"

#include "core/characters/player.h"
#include "core/characters/player_manager_object.h"
#include "core/math/game_random_math.h"
#include "core/scene/arena.h"
#include "core/scene/scene_movement.h"
#include "core/scripting/script_random_player_position.h"
#include "core/session/gameplay_crt_random.h"
#include "ui/game/minimap.h"

#include <cmath>
#include <stdexcept>

namespace pal4::portable {
namespace {
class Runtime final:public IScriptRandomPlayerPositionRuntime,private IGameRandomMathRuntime {
    static constexpr std::uint32_t manager=0x10000u,evf=0x20000u,movement=0x30000u,map=0x40000u;
    static constexpr std::uint32_t records=0x10000000u,clumps=0x20000000u,record_stride=0x100u;
    static constexpr auto slot_stride=PlayerManagerObject::kElementBytes;
    PlayerRoster& players_;
    SceneMovement& movement_;
    SceneMinimap& map_;
    const ArenaResources& arena_;
    GameplayCrtRandom& random_;
    std::optional<std::uint32_t> moved_;

    static void Need(bool value){if(!value)throw std::logic_error("invalid random player position owner");}
    static std::uint32_t Slot(std::uint32_t player){
        Need(player>=manager && (player-manager)%slot_stride==0 && (player-manager)/slot_stride<4);
        return (player-manager)/slot_stride;
    }
    std::int32_t FloatToSeed(float)override{throw std::logic_error("random position must use the existing CRT stream");}
    void SetRandomSeed(std::int32_t)override{throw std::logic_error("random position must not reseed");}
    std::int32_t RandomInteger()override{return random_.Next15(CrtRandomSite::game);}
public:
    Runtime(PlayerRoster& players,SceneMovement& floor,SceneMinimap& minimap,const ArenaResources& arena,GameplayCrtRandom& random)
        :players_(players),movement_(floor),map_(minimap),arena_(arena),random_(random){
        Need(players.Prepared() && arena.description.event_collision_cache && arena.event_collisions.size()==arena.catalog.events.size() && arena.catalog.events.size()<65536);
    }
    bool Moved()const{return moved_.has_value();}
    std::uint32_t PlayerManager()override{return manager;}
    std::uint32_t PlayerByIndex(std::uint32_t owner,std::int32_t index)override{
        Need(owner==manager);
        return index>=0 && index<4?manager+static_cast<std::uint32_t>(index)*slot_stride:0u;
    }
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address==manager+0x2c50u)return players_.Leader();
        Need(address>=records);
        const auto index=(address-records)/record_stride;
        const auto offset=(address-records)%record_stride;
        const auto& event=arena_.catalog.events.at(index);
        if(offset==4)return event.effect_type;
        Need(offset==0x44u);
        if(event.clump.empty())return 0;
        Need(arena_.event_collisions.at(index).has_value());
        return clumps+index*record_stride;
    }
    float ReadFloat(std::uint32_t address)override{
        Need(address>=manager);
        const auto offset=(address-manager)%slot_stride;
        Need(offset>=0xacu && offset<=0xb4u && offset%4u==0);
        return players_.Slots()[Slot(address-offset)].position[(offset-0xacu)/4u];
    }
    double RandomComponent(float seed)override{return GameRandomMath::SignedUnit(seed,*this);}
    double RandomRadius(float min,float max,float seed)override{return GameRandomMath::InRange(min,max,seed,*this);}
    std::uint32_t CollisionWorld()override{return evf;}
    void ForEachCollisionObject(std::uint32_t world,ScriptCollisionProbe& probe)override{
        Need(world==evf);
        for(std::uint32_t i=0;i<arena_.catalog.events.size();++i)
            if(!ScriptRandomPlayerPosition::CheckCollision(records+i*record_stride,probe,*this))break;
    }
    std::uint32_t ProcessClumpCollision(const std::array<float,6>& s,std::uint32_t clump,std::array<std::uint8_t,24>&)override{
        if(!clump)return 0;
        Need(clump>=clumps && (clump-clumps)%record_stride==0);
        const auto& geometry=arena_.event_collisions.at((clump-clumps)/record_stride).value();
        for(const auto& atomic:geometry.atomics)
            if(ClosestFloorSegment(atomic.triangles,{s[0],s[1],s[2]},{s[3],s[4],s[5]}))return 1;
        return 0;
    }
    double ObjectProperty(std::uint32_t player)override{
        const auto sphere=ActorBindSphere(*players_.Slots()[Slot(player)].actor);
        Need(sphere.has_value());return static_cast<double>((*sphere)[3])*2.0;
    }
    std::uint32_t MovementAdapter()override{return movement;}
    bool CheckMovement(std::uint32_t adapter,std::array<float,3>& point,float above,float below)override{
        Need(adapter==movement);return movement_.CheckAndAdjust(point,above,below);
    }
    void SetTransform(std::uint32_t player,const std::array<float,3>& point,std::uint32_t flag)override{
        Need(flag==0);const auto slot=Slot(player);players_.SetPosition(slot,point);moved_=slot;
    }
    std::uint32_t MinimapManager()override{return map;}
    std::uint32_t UpdateGrid(std::uint32_t owner,std::uint32_t position,std::uint32_t rotation)override{
        Need(owner==map && moved_ && position==manager+*moved_*slot_stride+0xacu && rotation==position-12u);
        const auto& slot=players_.Slots()[*moved_];map_.UpdatePlayer(slot.position,slot.rotation);return 0;
    }
};
}
bool RelocatePlayerRandomly(PlayerRoster& players,SceneMovement& floor,SceneMinimap& minimap,const ArenaResources& arena,
                            GameplayCrtRandom& random,std::optional<std::int32_t> index,float minimum,float maximum){
    if(!std::isfinite(minimum) || !std::isfinite(maximum))throw std::invalid_argument("non-finite random player position radius");
    Runtime runtime(players,floor,minimap,arena,random);
    if(index)(void)ScriptRandomPlayerPosition::MoveIndexed(*index,minimum,maximum,runtime);
    else (void)ScriptRandomPlayerPosition::MoveCurrent(minimum,maximum,runtime);
    return runtime.Moved();
}
}
