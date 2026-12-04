#include "core/saves/game_data_save.h"
#include "core/inventory/inventory_save.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace pal4;
using namespace pal4::portable;

namespace {
void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
struct TempRoot {
    std::filesystem::path path=std::filesystem::temp_directory_path()/"pal4-inventory-save"/
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    TempRoot(){std::filesystem::create_directories(path/"save");}
    ~TempRoot(){std::error_code error;std::filesystem::remove_all(path,error);}
};
void WriteBytes(const std::filesystem::path& path,const std::vector<std::byte>& bytes){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    Check(bool(out),"write inventory fixture");
}
std::vector<std::byte> ReadBytes(const std::filesystem::path& path){
    std::ifstream input(path,std::ios::binary);Check(bool(input),"open inventory fixture");
    std::vector<char> chars((std::istreambuf_iterator<char>(input)),{});std::vector<std::byte> bytes(chars.size());
    std::transform(chars.begin(),chars.end(),bytes.begin(),[](char value){return static_cast<std::byte>(static_cast<unsigned char>(value));});return bytes;
}
EquipmentDefinition TestEquipment(){
    EquipmentDefinition value;value.id=501;value.type=1;value.skill=0;
    value.stats.core={120,4,30,8,9,10,11,12};value.stats.rates={.1f,.2f,.3f,.4f};
    value.stats.attack={1,2,3,4,5,6};value.stats.react={.11f,.12f,.13f,.14f,.15f,.16f};
    value.stats.extract={.21f,.22f,.23f,.24f,.25f,.26f};value.stats.elements={7,8,9,10,11};
    const auto add=[&](std::string name,std::uint32_t type,RoleValue data){value.fields.push_back({std::move(name),type,std::move(data)});};
    add("ID",1u,value.id);add("TYPE",1u,value.type);add("EA_SKILL_ID",1u,value.skill);
    add("EA_NAME",2u,std::string("test sword"));add("EA_DESCRIPTION",2u,std::string("sword description"));
    add("EA_LING_INFO",2u,std::string{});add("EA_EF1",2u,std::string{});add("EA_MODEL",2u,std::string("model"));
    add("EA_TEXTURE",2u,std::string("texture"));add("EA_EF2",2u,std::string{});add("EA_LING_NAME",2u,std::string{});
    add("EA_LHAND",2u,std::string{});add("EA_RHAND",2u,std::string{});add("EA_EF3",2u,std::string{});
    for(const auto name:{"ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT","ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT","EA_PRICE","EA_LING_CAPACITY","EA_FORGE_POTENTIAL"})add(name,1u,std::uint32_t{3});
    add("CA_MAX_HP",1u,value.stats.core[0]);add("CA_ADDITIONAL_RAGE",1u,value.stats.core[1]);
    add("CA_MAX_MP",1u,value.stats.core[2]);add("CA_PHYSICAL",1u,value.stats.core[3]);add("CA_TOUGHNESS",1u,value.stats.core[4]);
    add("CA_SPEED",1u,value.stats.core[5]);add("CA_LUCKY",1u,value.stats.core[6]);add("CA_WILL",1u,value.stats.core[7]);
    for(const auto [name,number]:std::array<std::pair<const char*,float>,4>{{{"CA_ADDITIONAL_CRITICAL",.1f},{"CA_FEND_OFF",.2f},{"CA_ADDITIONAL_HITTING",.3f},{"CA_PAY_FOR_SPARE",.4f}}})add(name,3u,number);
    constexpr std::array channels{"PHYSICAL","WATER","FIRE","THUNDER","AIR","EARTH"};
    for(std::size_t i=0;i<channels.size();++i){
        add(std::string("CA_ATTACK_")+channels[i]+"_ADDITIONAL",1u,value.stats.attack[i]);
        add(std::string("CA_ATTACK_")+channels[i]+"_REACT",3u,value.stats.react[i]);
        add(std::string("CA_ATTACK_")+channels[i]+"_EXTRACT",3u,value.stats.extract[i]);
    }
    for(const auto [name,number]:std::array<std::pair<const char*,std::uint32_t>,5>{{{"EFE_WATER",7},{"EFE_FIRE",8},{"EFE_THUNDER",9},{"EFE_AIR",10},{"EFE_EARTH",11}}})add(name,1u,number);
    return value;
}
void GeneratedRoundtrip(){
    PropertyCatalog properties;properties.emplace(101,PropertyDefinition{101,0,"tonic"});
    properties.emplace(202,PropertyDefinition{202,3,"charm"});
    EquipmentCatalog definitions;definitions.definitions.emplace(501,TestEquipment());
    Inventory fresh(properties);fresh.InitializeGameDataCategories({});
    const auto fresh_state=fresh.CaptureSaveState();
    Check(fresh_state.game_data_categories_initialized &&
        std::all_of(fresh_state.game_data_categories.begin(),fresh_state.game_data_categories.end(),
                    [](const auto& category){return category.empty();}),"new inventory has three empty learned collections");
    EquipmentInventory fresh_equipment(definitions);
    NativeGameSaveArchiveBuffer fresh_output;WriteInventorySaveSection(fresh_output,fresh,fresh_equipment);
    Inventory inventory(properties);std::array<std::vector<std::uint32_t>,3> categories;categories[0]={8001u,8002u};inventory.InitializeGameDataCategories(std::move(categories));
    inventory.Add(101,3);inventory.Add(202,1);inventory.Remove(101,3);inventory.Add(101,4);
    inventory.AdjustMoney(1357);inventory.SetFeatured(0,3);
    EquipmentInventory equipment(definitions);(void)equipment.Acquire(501);(void)equipment.Acquire(501);
    NativeGameSaveArchiveBuffer output;WriteInventorySaveSection(output,inventory,equipment);
    TempRoot root;WriteBytes(root.path/"save/0.dat",output.Bytes());
    Inventory loaded_items(properties);loaded_items.InitializeGameDataCategories({});EquipmentInventory loaded_equipment(definitions);
    NativeGameSaveArchiveReader input;Check(input.OpenSlot(root.path,0),"open generated inventory section");
    ReadInventorySaveSection(input,loaded_items,loaded_equipment);Check(input.Remaining()==0,"section consumes exact generated bytes");
    input.Close();
    NativeGameSaveArchiveBuffer rebuilt;WriteInventorySaveSection(rebuilt,loaded_items,loaded_equipment);
    Check(rebuilt.Bytes()==output.Bytes(),"owner capture/restore rebuilds original inventory wire bytes");
    Check(loaded_items.Money()==1357 && loaded_items.Count(101)==4 && loaded_items.Count(202)==1,"ordinary item counts and money restored");
    Check(loaded_items.CaptureSaveState().game_data_categories[0]==std::vector<std::uint32_t>({8001u,8002u}),
        "cold load replaces empty learned collections with saved progress");
    Check(loaded_items.FindSequence(2,3)->id==202 && loaded_items.FindSequence(3,0)->id==101,"original ordinary item sequences retained across removal gaps");
    Check(loaded_equipment.Instances().size()==2 && loaded_equipment.Recent().size()==2,"full equipment snapshots and recent sequence restored");

    auto truncated=output.Bytes();truncated.pop_back();WriteBytes(root.path/"save/0.dat",truncated);
    NativeGameSaveArchiveReader broken;Check(broken.OpenSlot(root.path,0),"open truncated inventory section");
    bool rejected=false;try{ReadInventorySaveSection(broken,loaded_items,loaded_equipment);}catch(const std::exception&){rejected=true;}
    Check(rejected,"truncated inventory section rejected");
    NativeGameSaveArchiveBuffer after;WriteInventorySaveSection(after,loaded_items,loaded_equipment);
    Check(after.Bytes()==rebuilt.Bytes(),"failed section read leaves both live owners unchanged");
}
void Originals(const std::filesystem::path& game_root,const std::filesystem::path& save_root){
    auto database_root=game_root;if(!std::filesystem::exists(database_root/"database.cpk") && std::filesystem::exists(database_root/"gamedata"/"database.cpk"))database_root/="gamedata";
    const auto database=ReadOriginalDatabasePackage(database_root);const auto player=ReadOriginalPlayerData(database);
    Inventory inventory(database.properties);EquipmentInventory equipment(player.equipment);unsigned slots=0;
    TempRoot archive_root;
    for(int slot=0;slot<100;++slot){
        const auto path=save_root/"save"/(std::to_string(slot)+".dat");if(!std::filesystem::exists(path))continue;
        std::filesystem::copy_file(path,archive_root.path/"save"/(std::to_string(slot)+".dat"),std::filesystem::copy_options::overwrite_existing);
        NativeGameSaveArchiveReader input;GameSaveHeader header;Check(input.OpenSlot(archive_root.path,slot),"open original save");
        const auto marker=input.ReadMarker();Check(marker && input.ReadHeader(header),"original save header");
        (void)ReadGameDataSaveSection(input);const auto section_start=input.Position();
        ReadInventorySaveSection(input,inventory,equipment);const auto section_end=input.Position();
        Check(input.ReadMarker()=="P_MGR_SERIALIZE_FLAG","Inventory cursor reaches original PlayerManager marker");
        const auto bytes=ReadBytes(path);Check(section_end>=section_start && section_end<=bytes.size(),"original Inventory bounds");
        NativeGameSaveArchiveBuffer rebuilt;WriteInventorySaveSection(rebuilt,inventory,equipment);
        const auto begin=bytes.begin()+static_cast<std::ptrdiff_t>(section_start),end=bytes.begin()+static_cast<std::ptrdiff_t>(section_end);
        Check(rebuilt.Bytes()==std::vector<std::byte>(begin,end),"original Inventory section semantically re-encodes byte-for-byte");++slots;
    }
    Check(slots>0,"original save files supplied");
    std::cout<<"original Inventory section owner decode/re-encode byte-identical: "<<slots<<" slots\n";
}
}
int main(int argc,char** argv){try{
    GeneratedRoundtrip();std::cout<<"generated Inventory owner roundtrip passed\n";
    if(argc>1)Originals(argv[1],argc>2?argv[2]:argv[1]);
    std::cout<<"original Inventory shared codecs, owner restore, failure isolation and sequence state passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
