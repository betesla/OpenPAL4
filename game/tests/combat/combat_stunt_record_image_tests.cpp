#include "core/combat/combat_stunt_record_image.h"
#include "core/objects/object_memory.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include <stdexcept>
#include <string>
using namespace pal4::portable;
int main(int argc,char** argv){
    if(argc!=2)throw std::invalid_argument("original game data path required");
    const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(argv[1]));ObjectMemory memory;
    const auto before=memory.AllocationCount();
    {
        CombatStuntRecordImage image(memory,data.stunt.at(15001));const auto record=image.Address();
        if(memory.ReadDword(record)!=15001u || memory.ReadDword(record+4u)!=1u || memory.ReadDword(record+112u)!=17057u || memory.ReadDword(record+116u)!=10u || memory.ReadDword(record+132u)!=0u || memory.ReadDword(record+136u)!=2u)throw std::logic_error("original Stunt fields");
        const auto read=[&](std::uint32_t header){std::string result;const auto address=memory.ReadDword(header+4u),length=memory.ReadDword(header+8u);for(std::uint32_t i=0;i<length;++i)result.push_back(static_cast<char>(memory.ReadByte(address+i)));return result;};
        if(read(record+144u)!="X01" || read(record+176u)!="H_401_X01_1" || read(record+192u)!="hook_ef_pos" || memory.ReadByte(memory.ReadDword(record+148u)-1u)!=0xfeu)throw std::logic_error("original Stunt text fields");
    }
    if(memory.AllocationCount()!=before)throw std::logic_error("Stunt image leaked allocations");
    auto invalid=data.stunt.at(15001);invalid.fields.erase("TARGET_BIND");bool rejected=false;
    try{CombatStuntRecordImage image(memory,invalid);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected || memory.AllocationCount()!=before)throw std::logic_error("invalid Stunt image leaked allocations");
}
