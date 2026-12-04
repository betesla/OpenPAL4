#include "core/combat/combat_property_record_image.h"
#include "core/objects/object_memory.h"
#include "core/resources/original_database.h"
#include "core/session/game_data_property_registry.h"
#include "core/resources/game_database_static_text.h"
#include "core/session/game_data_resource_names.h"
#include <algorithm>
#include <array>
#include <bit>
#include <limits>
#include <stdexcept>
#include <vector>
namespace pal4::portable {
namespace {struct Schema final:pal4::IGameDataPropertyRegistryRuntime {
 void InitializeGlobalStorage()override{} void RegisterGlobalCleanup()override{} void CleanupGlobalStorage()override{}
 std::string SourceName(std::uint32_t a)override{
  // Addresses and order are GameDataPropertyFieldNames::Initialize's two groups.
  static constexpr std::array<std::string_view,7> core{"PA_NAME","PA_DESCRIPTION","PA_PROPERTY","PA_ICON","PA_MODEL","PA_TEXTURE","PA_ATTACHED_EFFECT"};
  static constexpr std::array<std::string_view,5> extra{"PA_PRICE","PA_ATTACHED_SKILL","PRIZE_LEVEL","PA_ATK_TYPE","CANDROP"};
  if(a>=0x8ef080u && a<0x8ef080u+16u*core.size() && (a-0x8ef080u)%16u==0)return std::string(core[(a-0x8ef080u)/16u]);
  if(a>=0x8ef030u && a<0x8ef030u+16u*extra.size() && (a-0x8ef030u)%16u==0)return std::string(extra[(a-0x8ef030u)/16u]);
  auto n=pal4::GameDatabaseStaticText::NameAt(a);if(!n)n=pal4::GameDataResourceNames::NameAt(a);if(!n)throw std::out_of_range("Property schema field");return std::string(*n);
 }
 std::string ErrorSuffix()override{return {};}
 void AppendField(std::vector<pal4::GameDataFieldDescriptor>& f,pal4::GameDataFieldDescriptor d)override{f.push_back(std::move(d));}
 void Sort(std::vector<pal4::GameDataFieldDescriptor>& f)override{std::sort(f.begin(),f.end(),[](const auto& a,const auto& b){return a.name<b.name;});}
 std::uint8_t ProcessCollection(std::uint32_t,const std::vector<pal4::GameDataFieldDescriptor>&)override{throw std::logic_error("Property schema is not a collection");}
};}
struct CombatPropertyRecordImage::Impl {
 ObjectMemory& memory;std::uint32_t address{};std::vector<std::uint32_t> texts;
 Impl(ObjectMemory& m,const OriginalTable& table,std::uint32_t id):memory(m){
  auto field=std::find_if(table.fields.begin(),table.fields.end(),[](const auto& f){return f.name=="ID";});if(field==table.fields.end())throw std::invalid_argument("Property ID field");const auto idcol=std::size_t(field-table.fields.begin());
  auto row=std::find_if(table.rows.begin(),table.rows.end(),[&](const auto& r){return idcol<r.size() && std::holds_alternative<std::uint32_t>(r[idcol]) && std::get<std::uint32_t>(r[idcol])==id;});if(row==table.rows.end() || row->size()!=table.fields.size())throw std::invalid_argument("unknown Property record");
  Schema schema;pal4::GameDataPropertyRegistry registry;const auto& fields=registry.Initialize(schema);address=memory.Allocate(168u);
  try{for(std::uint32_t i=0;i<168u;i+=4u)memory.WriteDword(address+i,0u);
   for(const auto& f:fields){auto it=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& col){return col.name==f.name;});if(it==table.fields.end())throw std::invalid_argument("missing Property field "+f.name);const auto& v=row->at(std::size_t(it-table.fields.begin()));const bool text=f.kind==pal4::GameDataFieldKind::text;if(f.offset%4u || f.offset+(text?16u:4u)>168u)throw std::logic_error("invalid Property field offset");
    if(text){const auto* str=std::get_if<std::string>(&v);if(!str)throw std::invalid_argument("invalid Property text "+f.name);if(str->empty())continue;if(str->size()>std::numeric_limits<std::uint32_t>::max()-2u)throw std::length_error("Property text");const auto length=static_cast<std::uint32_t>(str->size()),token=memory.Allocate(length+2u);try{texts.push_back(token);}catch(...){(void)memory.Free(token);throw;}memory.WriteByte(token,0xfeu);for(std::uint32_t i=0;i<length;++i)memory.WriteByte(token+1u+i,static_cast<std::uint8_t>((*str)[i]));memory.WriteByte(token+1u+length,0u);memory.WriteDword(address+f.offset+4u,token+1u);memory.WriteDword(address+f.offset+8u,length);memory.WriteDword(address+f.offset+12u,length);}
    else{std::uint32_t word{};if(auto* n=std::get_if<std::uint32_t>(&v))word=*n;else if(auto* real=std::get_if<float>(&v))word=std::bit_cast<std::uint32_t>(*real);else throw std::invalid_argument("invalid Property numeric "+f.name);memory.WriteDword(address+f.offset,word);}
   }
  }catch(...){Clear();throw;}
 }
 ~Impl(){Clear();}void Clear(){for(auto t:texts)(void)memory.Free(t);texts.clear();if(address){(void)memory.Free(address);address=0;}}
};
CombatPropertyRecordImage::CombatPropertyRecordImage(ObjectMemory& m,const OriginalTable& t,std::uint32_t id):impl_(std::make_unique<Impl>(m,t,id)){}
CombatPropertyRecordImage::~CombatPropertyRecordImage()=default;
std::uint32_t CombatPropertyRecordImage::Address()const noexcept{return impl_->address;}
}
