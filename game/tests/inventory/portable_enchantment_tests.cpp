#include "core/inventory/portable_enchantment.h"
#include "core/inventory/equipment_inventory.h"
#include "core/inventory/inventory.h"
#include "core/characters/original_player_data.h"
#include "core/characters/player_equipment.h"
#include "core/resources/original_database.h"
#include <algorithm>
#include <bit>
#include <iostream>
#include <source_location>
#include <stdexcept>
using namespace pal4::portable;
static void Check(bool value,std::source_location at=std::source_location::current()){
    if(!value)throw std::runtime_error("portable enchantment contract failed at line "+std::to_string(at.line()));
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::invalid_argument("usage: portable_enchantment_tests <original gamedata>");
    const auto database=ReadOriginalDatabasePackage(argv[1]);const auto player=ReadOriginalPlayerData(database);
    Inventory inventory(database.properties);inventory.AdjustMoney(1000);
    PlayerRoster roster;PlayerEquipment equipment(roster,player.equipment);
    PortableEnchantment enchant(database.prescription_table,inventory,equipment);
    Check(enchant.LearnedRecipes().empty());
    Check(enchant.Evaluate(8059,0,ForgeOrigin::system).status==EnchantStatus::not_learned);
    Check(inventory.LearnPrescription(2,8059));const auto learned=enchant.LearnedRecipes();
    Check(learned.size()==1 && learned[0].id==8059 && learned[0].skill==7008 && !learned[0].name.empty());
    const auto capacity=[](const EquipmentDefinition& item){const auto field=std::find_if(item.fields.begin(),item.fields.end(),[](const auto& f){return f.name=="EA_LING_CAPACITY";});
        if(field==item.fields.end())throw std::runtime_error("missing original equipment magic");return std::bit_cast<std::int32_t>(std::get<std::uint32_t>(field->value));};
    const auto found=std::find_if(player.equipment.definitions.begin(),player.equipment.definitions.end(),[&](const auto& item){
        return item.second.type<7 && learned[0].eligible_categories[item.second.type]>0 && !item.second.skill && capacity(item.second)>=learned[0].required_magic;});
    Check(found!=player.equipment.definitions.end());
    const auto first=equipment.Acquire(found->first),other=equipment.Acquire(found->first);Check(first && other && first!=other);
    for(const auto& material:learned[0].materials){Check(inventory.HasDefinition(material.id));inventory.Add(material.id,static_cast<std::int32_t>(material.quantity));}
    const auto before=equipment.Stock().CaptureSaveState();const auto preview=enchant.Evaluate(8059,first,ForgeOrigin::shop);
    Check(preview.status==EnchantStatus::ready && preview.new_skill==7008 && preview.current_skill==0 && !preview.replacing && preview.fee==80);
    const auto* identity=&equipment.Instances().front();Check(enchant.Apply(8059,first,ForgeOrigin::shop).status==EnchantStatus::success);
    Check(&equipment.Instances().front()==identity && equipment.Instances().front().snapshot.skill==7008 && equipment.Instances().back().snapshot.skill==0 && inventory.Money()==920);
    const auto saved=equipment.Stock().CaptureSaveState();Check(saved.instances[0].skill==7008 && saved.instances[0].archive_texts[2]==learned[0].property && saved.instances[0].archive_texts[7]==learned[0].name);
    if(found->second.type<3)Check(saved.instances[0].archive_texts[6]==learned[0].effects[found->second.type]);
    else Check(saved.instances[0].archive_texts[6]==before.instances[0].archive_texts[6]);
    for(const auto& material:learned[0].materials){Check(inventory.Count(material.id)==0);inventory.Add(material.id,static_cast<std::int32_t>(material.quantity));}
    Check(enchant.Evaluate(8059,first,ForgeOrigin::system).status==EnchantStatus::same_skill);
    equipment.Stock().RestoreSaveState(saved);
    const auto restored=equipment.Stock().CaptureSaveState();
    Check(restored.instances[0].skill==7008 && restored.instances[0].archive_texts==saved.instances[0].archive_texts && restored.instances[1].skill==0);
    std::cout<<"original 8059 enchantment transaction and instance persistence verified\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
