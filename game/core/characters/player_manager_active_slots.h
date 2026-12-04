#pragma once
#include "core/characters/player_manager_object.h"
namespace pal4 {
// Original441450 active-slot iteration, shared by the numeric PC owner and
// live portable roster. Read each actual flag at its original turn; no copied
// PlayerManagerObjectState or precomputed active list is required.
template<class ReadFlag,class Visit>
void VisitActivePlayerSlots(std::uint32_t manager,const ReadFlag& flag,const Visit& visit){
    for(std::uint32_t index=0;index<PlayerManagerObject::kElementCount;++index)
        if(flag(index)!=0)visit(manager+index*PlayerManagerObject::kElementBytes);
}
}
