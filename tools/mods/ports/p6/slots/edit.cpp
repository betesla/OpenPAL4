#include "core/characters/original_player_data.h"
#include "core/inventory/inventory_save.h"
#include "core/resources/original_database.h"
#include "core/saves/game_save_snapshot.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace fs=std::filesystem;
std::string get(const pal4::BinaryXmlNode& n,const char* key){auto* a=n.FindAttribute(key);if(!a || !std::holds_alternative<std::string>(a->value))throw std::runtime_error(std::string("missing scene attribute ")+key);return std::get<std::string>(a->value);}
void set(pal4::BinaryXmlNode& n,const char* key,const std::string& v){for(auto& a:n.attributes)if(a.name==key){if(!std::holds_alternative<std::string>(a.value))throw std::runtime_error("scene attribute type");a.value=v;return;}throw std::runtime_error(std::string("missing scene attribute ")+key);}
int main(int argc,char** argv){try{
 if(argc!=4 && argc!=11)throw std::runtime_error("usage: tool GAMEDATA SOURCE inspect | tool GAMEDATA SOURCE OUTPUT X Y Z MONEY WORLD AREA DIFF");
 const auto db=ReadOriginalDatabasePackage(fs::u8path(argv[1]));const auto players=ReadOriginalPlayerData(db);
 auto snap=ReadGameSaveSnapshotFile(fs::u8path(argv[2]),db.properties,players.equipment);
 if(HasSaveLayers(snap.save_layers))throw std::runtime_error("layered source refused");
 auto& node=snap.after_inventory.arena;auto& pos=snap.after_inventory.player_manager.metadata.leader_position;
 std::cout<<"source world="<<get(node,"world")<<" area="<<get(node,"area")<<" diff="<<get(node,"diff")<<" story="<<snap.header.game_global<<" arena="<<snap.header.arena_record_id<<" money="<<snap.inventory.money<<" position="<<pos[0]<<","<<pos[1]<<","<<pos[2]<<"\n";
 if(argc==4){for(const auto& record:snap.inventory.records)if(record.id==3253)std::cout<<"wine item3253="<<record.count<<"\n";for(const auto& record:snap.inventory.records){const auto i=db.properties.find(record.id);if(i!=db.properties.end() && i->second.name.find("酒")!=std::string::npos)std::cout<<"item id="<<record.id<<" count="<<record.count<<" name="<<i->second.name<<"\n";}for(const auto& scene:db.scenes)if(scene.world=="Q04" && scene.scene=="CN11")std::cout<<"CN11 id="<<scene.id<<" title="<<scene.title<<"\n";return 0;}
 const fs::path output=fs::u8path(argv[3]);if(fs::exists(output))throw std::runtime_error("output exists");
 for(int i=0;i<3;i++)pos[i]=std::stof(argv[4+i]);const int money=std::stoi(argv[7]);if(money>=0)snap.inventory.money=money;
 const std::string world=argv[8],area=argv[9],diff=argv[10];
 if(world!="-"){
   const auto logical=diff=="-"?area:diff;auto it=std::find_if(db.scenes.begin(),db.scenes.end(),[&](const auto& x){return x.world==world && x.scene==logical;});
   if(it==db.scenes.end())throw std::runtime_error("target scene not in original DB");
   set(node,"world",world);set(node,"area",area);set(node,"diff",diff=="-"?"":diff);snap.header.arena_record_id=it->id;
 }
 Inventory inventory(db.properties);inventory.RestoreSaveState(snap.inventory);EquipmentInventory equipment(players.equipment);equipment.RestoreSaveState(snap.equipment);
 pal4::NativeGameSaveArchiveBuffer out;if(!out.WritePrefix(snap.marker,snap.header))throw std::runtime_error("prefix write");WriteGameDataSaveSection(out,snap.game_data);WriteInventorySaveSection(out,inventory,equipment);WriteGameSaveAfterInventory(out,snap.after_inventory);
 std::ofstream f(output,std::ios::binary|std::ios::out);if(!f)throw std::runtime_error("output create");const auto& bytes=out.Bytes();f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());f.close();if(!f)throw std::runtime_error("output write");
 const auto check=ReadGameSaveSnapshotFile(output,db.properties,players.equipment);
 if(check.inventory.money!=snap.inventory.money || check.after_inventory.player_manager.metadata.leader_position!=pos || get(check.after_inventory.arena,"world")!=get(node,"world") || get(check.after_inventory.arena,"area")!=get(node,"area") || get(check.after_inventory.arena,"diff")!=get(node,"diff"))throw std::runtime_error("roundtrip mismatch");
 std::cout<<"output world="<<get(node,"world")<<" area="<<get(node,"area")<<" diff="<<get(node,"diff")<<" arena="<<snap.header.arena_record_id<<" money="<<snap.inventory.money<<" position="<<pos[0]<<","<<pos[1]<<","<<pos[2]<<" bytes="<<bytes.size()<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
