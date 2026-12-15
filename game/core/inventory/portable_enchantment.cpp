#include "core/inventory/portable_enchantment.h"
#include "core/characters/player_equipment.h"
#include "core/inventory/equipment_inventory.h"
#include "core/inventory/inventory.h"
#include "core/resources/game_database_static_text.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <bit>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace pal4::portable {
namespace {
std::size_t Column(const OriginalTable& table,std::string_view name,std::uint32_t type){
    const auto found=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& field){return field.name==name;});
    if(found==table.fields.end() || found->type!=type)throw std::invalid_argument("invalid enchantment Prescription field: "+std::string(name));
    return static_cast<std::size_t>(found-table.fields.begin());
}
std::uint32_t Number(const std::vector<RoleValue>& row,std::size_t column){return std::get<std::uint32_t>(row.at(column));}
std::string Text(const std::vector<RoleValue>& row,std::size_t column){return std::get<std::string>(row.at(column));}
std::uint32_t EquipmentNumber(const EquipmentInstance& item,std::string_view name){
    const auto found=std::find_if(item.snapshot.fields.begin(),item.snapshot.fields.end(),[&](const auto& field){return field.name==name;});
    if(found==item.snapshot.fields.end() || found->type!=1 || !std::holds_alternative<std::uint32_t>(found->value))
        throw std::logic_error("invalid enchantment equipment field");
    return std::get<std::uint32_t>(found->value);
}
}
PortableEnchantment::PortableEnchantment(const OriginalTable& table,Inventory& inventory,PlayerEquipment& equipment)
    :inventory_(inventory),equipment_(equipment){
    const auto id=Column(table,"ID",1),type=Column(table,"TYPE",1),skill=Column(table,"PRA_SKILL_ID",1),magic=Column(table,"PRA_NEED_MAGIC",1);
    const auto name=Column(table,"PRA_NAME",2),description=Column(table,"PRA_DESCRIPTION",2),property=Column(table,"PRA_PROPERTY",2);
    const std::array effects{Column(table,"PRA_EF2",2),Column(table,"PRA_EF3",2),Column(table,"PRA_EF4",2)};
    std::array<std::size_t,7> categories{};
    for(std::size_t i=0;i<categories.size();++i){const auto field=GameDatabaseStaticText::NameAt(0x8ef958u+static_cast<std::uint32_t>(i)*16u);if(!field)throw std::logic_error("missing original enchantment category name");categories[i]=Column(table,*field,1);}
    std::array<std::size_t,4> materials{},quantities{};
    for(std::size_t i=0;i<4;++i){const auto prefix="P_MAT_"+std::to_string(i+1);materials[i]=Column(table,prefix,1);quantities[i]=Column(table,prefix+"_NUMBER",1);}
    for(const auto& row:table.rows){
        if(row.size()!=table.fields.size())throw std::invalid_argument("invalid enchantment Prescription row");
        if(Number(row,type)!=2)continue;
        EnchantRecipe recipe;recipe.id=Number(row,id);recipe.skill=Number(row,skill);
        recipe.name=Text(row,name);recipe.description=Text(row,description);recipe.property=Text(row,property);
        recipe.required_magic=std::bit_cast<std::int32_t>(Number(row,magic));
        for(std::size_t i=0;i<effects.size();++i)recipe.effects[i]=Text(row,effects[i]);
        for(std::size_t i=0;i<categories.size();++i)recipe.eligible_categories[i]=std::bit_cast<std::int32_t>(Number(row,categories[i]));
        std::map<std::uint32_t,std::uint32_t> unique;
        for(std::size_t i=0;i<4;++i){const auto quantity=Number(row,quantities[i]);if(std::bit_cast<std::int32_t>(quantity)>0)unique.emplace(Number(row,materials[i]),quantity);}
        for(const auto& [material,quantity]:unique)recipe.materials.push_back({material,quantity,false});
        if(std::any_of(recipes_.begin(),recipes_.end(),[&](const auto& existing){return existing.id==recipe.id;}))throw std::invalid_argument("duplicate enchantment recipe");
        recipes_.push_back(std::move(recipe));
    }
}
std::vector<EnchantRecipe> PortableEnchantment::LearnedRecipes()const{
    std::vector<EnchantRecipe> result;
    for(const auto& recipe:recipes_)if(inventory_.HasPrescription(2,recipe.id))result.push_back(recipe);
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return std::bit_cast<std::int32_t>(a.id)<std::bit_cast<std::int32_t>(b.id);});return result;
}
EnchantEvaluation PortableEnchantment::Evaluate(std::uint32_t id,std::uint32_t sequence,ForgeOrigin origin)const{
    if(origin!=ForgeOrigin::shop && origin!=ForgeOrigin::system)throw std::invalid_argument("invalid enchantment origin");
    EnchantEvaluation result;result.fee=origin==ForgeOrigin::shop?80u:0u;
    const auto recipe=std::find_if(recipes_.begin(),recipes_.end(),[&](const auto& value){return value.id==id;});
    if(recipe==recipes_.end())return result;
    result.new_skill=recipe->skill;
    if(!inventory_.HasPrescription(2,id)){result.status=EnchantStatus::not_learned;return result;}
    if(origin==ForgeOrigin::shop && inventory_.Money()<80){result.status=EnchantStatus::insufficient_money;return result;}
    const auto& instances=equipment_.Instances();
    const auto target=std::find_if(instances.begin(),instances.end(),[&](const auto& item){return item.sequence==sequence;});
    if(target==instances.end()){result.status=EnchantStatus::invalid_target;return result;}
    result.current_skill=target->snapshot.skill;result.replacing=result.current_skill!=0;
    result.current_magic=std::bit_cast<std::int32_t>(EquipmentNumber(*target,"EA_LING_CAPACITY"));
    if(equipment_.IsEquipped(sequence)){result.status=EnchantStatus::equipped_target;return result;}
    if(target->snapshot.type>=7 || recipe->eligible_categories[target->snapshot.type]<=0){result.status=EnchantStatus::wrong_category;return result;}
    for(const auto& material:recipe->materials){
        if(!inventory_.HasDefinition(material.id)){result.status=EnchantStatus::invalid_material;return result;}
        if(inventory_.Count(material.id)<material.quantity){result.status=EnchantStatus::missing_material;return result;}
    }
    if(result.current_magic<recipe->required_magic){result.status=EnchantStatus::insufficient_magic;return result;}
    if(result.current_skill && result.current_skill==result.new_skill){result.status=EnchantStatus::same_skill;return result;}
    result.status=EnchantStatus::ready;return result;
}
EnchantResult PortableEnchantment::Apply(std::uint32_t id,std::uint32_t sequence,ForgeOrigin origin){
    const auto evaluation=Evaluate(id,sequence,origin);if(evaluation.status!=EnchantStatus::ready)return {evaluation.status};
    const auto recipe=std::find_if(recipes_.begin(),recipes_.end(),[&](const auto& value){return value.id==id;});
    const auto& instances=equipment_.Instances();
    const auto target=std::find_if(instances.begin(),instances.end(),[&](const auto& item){return item.sequence==sequence;});
    EquipmentEnchantment value;value.skill=recipe->skill;value.info=recipe->property;value.name=recipe->name;
    if(target->snapshot.type<3)value.effect=recipe->effects[target->snapshot.type];
    const auto before=inventory_.CaptureSaveState();
    try{
        for(const auto& material:recipe->materials)inventory_.Remove(material.id,static_cast<std::int32_t>(material.quantity));
        if(evaluation.fee)inventory_.AdjustMoney(-static_cast<std::int32_t>(evaluation.fee));
        if(!equipment_.SetUnequippedEnchantment(sequence,value))throw std::logic_error("enchantment target changed");
    }catch(...){inventory_.RestoreSaveState(before);throw;}
    return {EnchantStatus::success};
}
}
