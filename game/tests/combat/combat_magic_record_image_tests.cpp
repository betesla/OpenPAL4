#include "core/combat/combat_magic_record_image.h"
#include "core/objects/object_memory.h"
#include "core/combat/original_combat_data.h"
#include "core/resources/original_database.h"
#include <array>
#include <stdexcept>
#include <string>
using namespace pal4::portable;
int main(int argc,char** argv){
    if(argc!=2)throw std::invalid_argument("original game data path required");
    const auto data=ReadOriginalCombatData(ReadOriginalDatabasePackage(argv[1]));ObjectMemory memory;
    const auto baseline=memory.AllocationCount();
    for(const auto [id,skill,cost,target]:{std::array{5000u,7500u,15u,2u},std::array{5702u,7702u,30u,2u},std::array{5701u,7701u,30u,4u}}){
        CombatMagicRecordImage image(memory,data.magic.at(static_cast<std::int32_t>(id)));const auto a=image.Address();
        if(memory.ReadDword(a)!=id || memory.ReadDword(a+72u)!=skill || memory.ReadDword(a+76u)!=cost || memory.ReadDword(a+80u)!=target)
            throw std::logic_error("original Magic scalar fields differ");
        const auto read=[&](std::uint32_t header){std::string result;const auto text=memory.ReadDword(header+4u),n=memory.ReadDword(header+8u);for(std::uint32_t i=0;i<n;++i)result.push_back(static_cast<char>(memory.ReadByte(text+i)));return result;};
        const auto expected=id==5000u?"H_XS001":id==5702u?"H_XS019":"H_XS021";
        if(read(a+120u)!=expected || read(a+136u)!=(id==5701u?"hook_area":"hook_ef_pos") || memory.ReadByte(memory.ReadDword(a+124u)-1u)!=0xfeu)
            throw std::logic_error("original Magic text fields differ");
    }
    if(memory.AllocationCount()!=baseline)throw std::logic_error("Magic image leaked allocations");
    auto invalid=data.magic.at(5702);invalid.fields.erase("TARGET_BIND");bool rejected=false;
    try{CombatMagicRecordImage image(memory,invalid);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected || memory.AllocationCount()!=baseline)throw std::logic_error("invalid Magic image leaked allocations");
}
