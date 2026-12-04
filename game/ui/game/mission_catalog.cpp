#include "ui/game/mission_catalog.h"
#include "core/session/game_data_mission_assignment.h"
#include <bit>
#include <set>
#include <stdexcept>

namespace pal4::portable {
namespace {
class Selection final:public IGameDataMissionAssignmentRuntime {
public:
    static constexpr unsigned manager=0x1000,table=0x2000,game=0x3000,records=0x100000;
    std::span<const OriginalMission> rows;const ScriptGlobals& globals;
    std::set<unsigned> allocations;unsigned next=0x10000000;
    Selection(std::span<const OriginalMission> r,const ScriptGlobals& g):rows(r),globals(g){
        if(r.size()>(0x10000000-records)/68)throw std::length_error("Mission source record count");
    }
    unsigned ReadWord(unsigned a)override{
        if(a==manager+4)return table;
        if(a==table+96)return rows.empty()?0:records;
        if(a==table+100)return records+unsigned(rows.size())*68;
        // GameSystemData::InitializeCoreStorage binds global_mvar then the 37
        // named variables; the ten maze variables are not Story slots.
        if(a==game+0x158)return 1;
        if(a==game+0x15c)return 1+38*4;
        if(a>=records){const auto n=(a-records)/68,offset=(a-records)%68;
            if(n>=rows.size())throw std::out_of_range("Mission record index");
            if(offset==4)return std::bit_cast<unsigned>(rows[n].required);
            if(offset==8)return std::bit_cast<unsigned>(rows[n].category);
        }
        throw std::out_of_range("Mission selection field");
    }
    unsigned AllocatePointerStorage(std::size_t count)override{
        if(count>UINT32_MAX/4)throw std::length_error("Mission pointer count");
        const auto token=next;next+=4;allocations.insert(token);return token;
    }
    void FreePointerStorage(unsigned a)override{if(a&&!allocations.erase(a))throw std::invalid_argument("Mission storage owner");}
    int ReleaseTemporaryStorage(unsigned a)override{FreePointerStorage(a);return 0;}
    unsigned GameState()override{return game;}
    std::int32_t CurrentLevel(unsigned owner,unsigned category)override{
        if(owner!=game)throw std::invalid_argument("Mission game owner");
        if(category>=38)return -1;
        return globals[category?10+category:0];
    }
};
}
MissionRecordSlots AssignedMissions(std::span<const OriginalMission> rows,const ScriptGlobals& globals){
    Selection runtime(rows,globals);GameDataMissionPointerArray assigned;
    (void)GameDataMissionAssignment::Refresh(Selection::manager,assigned,runtime);
    MissionRecordSlots result(assigned.records.size());
    for(std::size_t i=0;i<result.size();++i)if(const auto token=assigned.records[i]){
        const auto index=(token-Selection::records)/68;
        if(token<Selection::records||(token-Selection::records)%68||index>=rows.size())throw std::out_of_range("Mission record identity");
        const auto& r=rows[index];result[i]=MissionRecord{r.id,r.availability,r.title};
    }
    runtime.FreePointerStorage(assigned.begin_address);return result;
}
}
