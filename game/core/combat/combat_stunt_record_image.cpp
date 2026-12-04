#include "core/combat/combat_stunt_record_image.h"
#include "core/objects/object_memory.h"
#include "core/combat/original_combat_data.h"
#include "core/session/game_data_skill_registry.h"
#include "core/resources/game_database_static_text.h"
#include "core/session/game_data_resource_names.h"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {
struct Schema final:pal4::IGameDataSkillRegistryRuntime {
    void InitializeGlobalStorage()override{}
    void RegisterGlobalCleanup()override{}
    void CleanupGlobalStorage()override{}
    std::string SourceName(std::uint32_t a)override{auto name=pal4::GameDatabaseStaticText::NameAt(a);if(!name)name=pal4::GameDataResourceNames::NameAt(a);if(!name)throw std::out_of_range("Stunt schema field");return std::string(*name);}
    std::string ErrorSuffix()override{return {};}
    void AppendField(std::vector<pal4::GameDataSkillField>& fields,pal4::GameDataSkillField f)override{fields.push_back(std::move(f));}
    void Sort(std::vector<pal4::GameDataSkillField>& fields)override{std::sort(fields.begin(),fields.end(),[](const auto& a,const auto& b){return a.name<b.name;});}
    std::uint8_t ProcessCollection(std::uint32_t,const std::vector<pal4::GameDataSkillField>&)override{throw std::logic_error("Stunt schema is not an event collection");}
};
}
struct CombatStuntRecordImage::Impl {
    ObjectMemory& memory;std::uint32_t address{};std::vector<std::uint32_t> texts;
    Impl(ObjectMemory& m,const OriginalCombatRecord& record):memory(m){
        Schema schema;pal4::GameDataSkillRegistry registry;const auto& fields=registry.Initialize(schema);
        address=memory.Allocate(208u);
        try{
            for(std::uint32_t i=0;i<208u;i+=4u)memory.WriteDword(address+i,0u);
            for(const auto& field:fields){
                const auto* value=record.Find(field.name);const bool text=field.kind==pal4::GameDataFieldKind::text;
                if(!value || field.offset%4u || field.offset+(text?16u:4u)>208u)throw std::invalid_argument("invalid original Stunt field "+field.name);
                if(text){
                    const auto* str=std::get_if<std::string>(value);if(!str)throw std::invalid_argument("invalid original Stunt text "+field.name);
                    if(str->empty())continue;
                    if(str->size()>std::numeric_limits<std::uint32_t>::max()-2u)throw std::length_error("Stunt text");
                    const auto length=static_cast<std::uint32_t>(str->size());const auto token=memory.Allocate(length+2u);
                    try{texts.push_back(token);}catch(...){(void)memory.Free(token);throw;}
                    memory.WriteByte(token,0xfeu);
                    for(std::uint32_t i=0;i<length;++i)memory.WriteByte(token+1u+i,static_cast<std::uint8_t>((*str)[i]));
                    memory.WriteByte(token+1u+length,0u);memory.WriteDword(address+field.offset+4u,token+1u);memory.WriteDword(address+field.offset+8u,length);memory.WriteDword(address+field.offset+12u,length);
                }else{
                    std::uint32_t word{};
                    if(const auto* integer=std::get_if<std::uint32_t>(value))word=*integer;
                    else if(const auto* number=std::get_if<float>(value))word=std::bit_cast<std::uint32_t>(*number);
                    else throw std::invalid_argument("invalid original Stunt number "+field.name);
                    memory.WriteDword(address+field.offset,word);
                }
            }
        }catch(...){Clear();throw;}
    }
    ~Impl(){Clear();}
    void Clear(){for(const auto text:texts)(void)memory.Free(text);texts.clear();if(address){(void)memory.Free(address);address=0;}}
};
CombatStuntRecordImage::CombatStuntRecordImage(ObjectMemory& m,const OriginalCombatRecord& r):impl_(std::make_unique<Impl>(m,r)){}
CombatStuntRecordImage::~CombatStuntRecordImage()=default;
std::uint32_t CombatStuntRecordImage::Address()const noexcept{return impl_->address;}
}
