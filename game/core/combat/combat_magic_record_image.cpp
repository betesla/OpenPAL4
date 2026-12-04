#include "core/combat/combat_magic_record_image.h"
#include "core/objects/object_memory.h"
#include "core/combat/original_combat_data.h"
#include "core/session/game_data_magic_registry.h"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
struct Schema final:pal4::IGameDataMagicRegistryRuntime {
    void InitializeGlobalStorage()override{}
    void RegisterGlobalCleanup()override{}
    void CleanupGlobalStorage()override{}
    std::string ErrorSuffix()override{return {};}
    void AppendField(std::vector<pal4::GameDataFieldDescriptor>& fields,pal4::GameDataFieldDescriptor field)override{fields.push_back(std::move(field));}
    void Sort(std::vector<pal4::GameDataFieldDescriptor>& fields)override{std::sort(fields.begin(),fields.end(),[](const auto& a,const auto& b){return a.name<b.name;});}
    std::uint8_t ProcessCollection(std::uint32_t,const std::vector<pal4::GameDataFieldDescriptor>&)override{throw std::logic_error("Magic schema is not an event collection");}
};
}
struct CombatMagicRecordImage::Impl {
    ObjectMemory& memory;std::uint32_t address{};std::vector<std::uint32_t> texts;
    Impl(ObjectMemory& m,const OriginalCombatRecord& record):memory(m){
        Schema schema;pal4::GameDataMagicRegistry registry;const auto& fields=registry.Initialize(schema);
        address=memory.Allocate(152u);
        try{
            for(std::uint32_t i=0;i<152u;i+=4u)memory.WriteDword(address+i,0u);
            for(const auto& field:fields){
                const auto* value=record.Find(field.name);const bool text=field.kind==pal4::GameDataFieldKind::text;
                if(!value || field.offset%4u || field.offset+(text?16u:4u)>152u)throw std::invalid_argument("invalid original Magic field "+field.name);
                if(text){const auto* str=std::get_if<std::string>(value);if(!str)throw std::invalid_argument("invalid original Magic text "+field.name);
                    if(str->empty())continue;
                    if(str->size()>std::numeric_limits<std::uint32_t>::max()-2u)throw std::length_error("Magic text");
                    const auto length=static_cast<std::uint32_t>(str->size()),token=memory.Allocate(length+2u);
                    try{texts.push_back(token);}catch(...){(void)memory.Free(token);throw;}
                    memory.WriteByte(token,0xfeu);for(std::uint32_t i=0;i<length;++i)memory.WriteByte(token+1u+i,static_cast<std::uint8_t>((*str)[i]));
                    memory.WriteByte(token+1u+length,0u);memory.WriteDword(address+field.offset+4u,token+1u);memory.WriteDword(address+field.offset+8u,length);memory.WriteDword(address+field.offset+12u,length);
                }else{std::uint32_t word{};if(const auto* integer=std::get_if<std::uint32_t>(value))word=*integer;
                    else if(const auto* number=std::get_if<float>(value))word=std::bit_cast<std::uint32_t>(*number);
                    else throw std::invalid_argument("invalid original Magic number "+field.name);
                    memory.WriteDword(address+field.offset,word);}
            }
        }catch(...){Clear();throw;}
    }
    ~Impl(){Clear();}
    void Clear(){for(const auto text:texts)(void)memory.Free(text);texts.clear();if(address){(void)memory.Free(address);address=0;}}
};
CombatMagicRecordImage::CombatMagicRecordImage(ObjectMemory& m,const OriginalCombatRecord& r):impl_(std::make_unique<Impl>(m,r)){}
CombatMagicRecordImage::~CombatMagicRecordImage()=default;
std::uint32_t CombatMagicRecordImage::Address()const noexcept{return impl_->address;}
}
