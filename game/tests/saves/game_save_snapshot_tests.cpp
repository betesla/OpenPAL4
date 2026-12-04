#include "core/saves/game_save_snapshot.h"
#include "core/inventory/inventory_save.h"
#include "core/resources/original_database.h"
#include "core/characters/original_player_data.h"
#include "core/saves/save_catalog.h"
#include "ui/game/minimap.h"
#include "core/resources/package.h"
#include <fstream>
#include <algorithm>
#include <bit>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;
namespace {
std::string Text(const pal4::BinaryXmlNode& node, std::string_view name) {
    const auto* attr=node.FindAttribute(name);
    if(!attr)throw std::runtime_error("missing saved scene attribute: "+std::string(name));
    const auto* value=std::get_if<std::string>(&attr->value);
    if(!value)throw std::runtime_error("saved scene attribute is not text");
    return *value;
}
void Dump(const pal4::BinaryXmlNode& node,unsigned depth=0) {
    std::cout<<std::string(depth,' ')<<node.name;
    for(const auto& attribute:node.attributes){
        std::cout<<' '<<attribute.name<<'=';
        std::visit([](const auto& value){if constexpr(requires{std::cout<<value;})std::cout<<value;else std::cout<<"<binary-or-empty>";},attribute.value);
    }
    std::cout<<'\n';for(const auto& child:node.children)Dump(child,depth+1);
}
std::int32_t& Stat(PlayerRoleSaveState& role,std::string_view name) {
    const auto field=std::find_if(role.player_fields.begin(),role.player_fields.end(),
        [name](const auto& candidate){return candidate.name==name;});
    if(field==role.player_fields.end())throw std::runtime_error("rest fixture: missing player field");
    return std::get<std::int32_t>(field->value);
}
void RestFixture(const std::filesystem::path& source,const std::filesystem::path& destination,
                 const PropertyCatalog& properties,const EquipmentCatalog& equipment) {
    constexpr int source_slot=2;
    pal4::NativeGameSaveArchiveReader archive;
    pal4::GameSaveHeader header;
    if(!archive.OpenSlot(source,source_slot) || !archive.ReadMarker() || !archive.ReadHeader(header))
        throw std::runtime_error("rest fixture: unreadable source slot 2");
    const auto game=ReadGameDataSaveSection(archive);
    Inventory inventory(properties);EquipmentInventory equipped(equipment);
    ReadInventorySaveSection(archive,inventory,equipped);
    const auto prefix_size=archive.Position();
    auto state=ReadGameSaveAfterInventory(archive);
    if(game.mvar!=11500 || Text(state.arena,"world")!="Q01" || Text(state.arena,"area")!="N02" ||
       state.player_manager.metadata.leading!=0u)
        throw std::runtime_error("rest fixture: source must be Q01/N02 story 11500 with leader slot zero");
    auto& leader=state.player_manager.roles[0];
    if(Stat(leader,"CA_HP")!=352 || Stat(leader,"CA_MAX_HP")!=357 ||
       Stat(leader,"CA_MP")!=39 || Stat(leader,"CA_MAX_MP")!=39)
        throw std::runtime_error("rest fixture: unexpected original leader vitality");
    Stat(leader,"CA_MP")=24;
    pal4::NativeGameSaveArchiveBuffer suffix;
    WriteGameSaveAfterInventory(suffix,state);
    std::ifstream original(source/"save"/"2.dat",std::ios::binary);
    std::vector<char> prefix(static_cast<std::size_t>(prefix_size));
    if(!original.read(prefix.data(),static_cast<std::streamsize>(prefix.size())))
        throw std::runtime_error("rest fixture: cannot copy validated save prefix");
    if(!std::filesystem::create_directory(destination))
        throw std::runtime_error("rest fixture: destination must be a fresh directory");
    std::filesystem::create_directory(destination/"save");
    std::ofstream output(destination/"save"/"0.dat",std::ios::binary);
    output.write(prefix.data(),static_cast<std::streamsize>(prefix.size()));
    output.write(reinterpret_cast<const char*>(suffix.Bytes().data()),static_cast<std::streamsize>(suffix.Bytes().size()));
    output.close();
    if(!output)throw std::runtime_error("rest fixture: cannot write private slot");
    auto readback=ReadGameSaveSnapshot(destination,0,properties,equipment);
    if(readback.game_data.mvar!=game.mvar ||
       readback.after_inventory.player_manager!=state.player_manager ||
       Text(readback.after_inventory.arena,"area")!="N02")
        throw std::runtime_error("rest fixture: serializer round trip mismatch");
    std::cout<<"rest fixture ready: "<<destination<<" leader HP=352/357 MP=24/39\n";
}
}
int main(int argc,char** argv) try {
    const bool rest_fixture=argc==5 && std::string_view(argv[3])=="--make-q01-rest-fixture";
    if(argc!=3 && argc!=4 && !rest_fixture)
        throw std::runtime_error("usage: game_save_snapshot_tests GAME_DATA GAME_ROOT [--dump-slot0 | --make-q01-rest-fixture NEW_ROOT]");
    const auto database=ReadOriginalDatabasePackage(argv[1]);
    const auto players=ReadOriginalPlayerData(database);
    if(rest_fixture){RestFixture(argv[2],argv[4],database.properties,players.equipment);return 0;}
    const bool inspect=argc==4 && std::string_view(argv[3])=="--inspect-slot0";
    SaveCatalog catalog(argv[2]);
    unsigned read{},q01{};
    for(int slot=0;slot<100;++slot) {
        if(!catalog.ReadSlot(slot).header)continue;
        const auto save=ReadGameSaveSnapshot(argv[2],slot,database.properties,players.equipment);
        const auto world=Text(save.after_inventory.arena,"world");
        const auto area=Text(save.after_inventory.arena,"area");
        if(argc==4 && slot==0){
            if(inspect){
                std::ifstream input(std::filesystem::path(argv[1])/"scenedata.cpk",std::ios::binary);
                if(!input)throw std::runtime_error("scene package is unavailable");
                PackageReader package(input);
                SceneMinimap map(world,area,[&](auto name)->std::optional<std::vector<std::uint8_t>>{
                    if(!package.Find(name))return {};
                    return package.Read(name);
                });
                for(const auto& entry:save.after_inventory.arena_cache.entries)
                    if(entry.names[0]==world && entry.names[1]==area){
                        if(map.LayerCount()!=entry.minimap_elements.size())throw std::runtime_error("saved minimap layers differ from scene resources");
                        map.RestoreSaveSnapshot(entry.minimap_header,entry.minimap_elements);
                        std::size_t explored=0;
                        for(std::size_t i=0;i<entry.minimap_elements.size();++i){
                            map.SelectLayer(i);const auto* image=map.ActiveImage();
                            const auto stride=(image->width+31u)/32u;
                            const auto& words=entry.minimap_elements[i];
                            for(unsigned y=0;y<image->height;++y)for(unsigned x=0;x<image->width;++x){
                                const auto word=words.at(std::size_t(y)*stride+x/32u);
                                if((word & (1u<<(x%32u)))!=0u){
                                    ++explored;
                                    if(image->rgba[(std::size_t(y)*image->width+x)*4+3]!=254u)
                                        throw std::runtime_error("saved minimap center was not restored");
                                }
                            }
                        }
                        std::cout<<"minimap_header="<<entry.minimap_header<<" minimap_layers="<<entry.minimap_elements.size()<<" explored_centers="<<explored<<'\n';
                    }
                for(unsigned i=0;i<save.after_inventory.player_manager.roles.size();++i){
                    const auto& role=save.after_inventory.player_manager.roles[i];
                    for(const auto& [label,fields]:{std::pair{"basic",&role.basic_fields},std::pair{"player",&role.player_fields}})for(const auto& a:*fields){
                        std::cout<<"role="<<i<<" group="<<label<<' '<<a.name<<'=';
                        std::visit([](const auto& value){if constexpr(requires{std::cout<<value;})std::cout<<value;else std::cout<<"<binary-or-empty>";},a.value);
                        std::cout<<'\n';
                    }
                }
            } else {
            Dump(save.after_inventory.arena);Dump(save.after_inventory.camera_manager);Dump(save.after_inventory.actor_control);
            for(const auto& entry:save.after_inventory.arena_cache.entries){
                std::cout<<"cache "<<entry.names[0]<<'/'<<entry.names[1]<<" minimap="<<entry.minimap_header<<'\n';
                for(unsigned group=0;group<2;++group)for(const auto& child:entry.groups[group]){
                    std::cout<<"group="<<group<<" id="<<child.id<<'\n';Dump(child.document.Root());
                }
            }
            }
        }
        std::cout<<"slot="<<slot<<" world="<<world<<" area="<<area
                 <<" diff="<<Text(save.after_inventory.arena,"diff")
                 <<" story="<<save.game_data.mvar
                 <<" leader="<<save.after_inventory.player_manager.metadata.leading
                 <<" caches="<<save.after_inventory.arena_cache.entries.size()<<'\n';
        ++read;
        if(world=="Q01")++q01;
    }
    if(!read || (!inspect && !q01))throw std::runtime_error("no complete original Q01 saves found");
    std::cout<<"complete_original_saves="<<read<<" q01_saves="<<q01<<'\n';
    return 0;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
