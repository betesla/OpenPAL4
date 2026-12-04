#include "core/inventory/equipment_inventory.h"
#include "core/characters/original_player_data.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <set>
using namespace pal4::portable;
namespace {
void Check(bool ok){if(!ok)throw std::runtime_error("equipment acquisition contract");}
}
// The same numeric input file drives the original 4C44A0 instruction oracle.
int main(int argc,char** argv)try{
    if(argc==4 && std::string_view(argv[1])=="--export-original"){
        const auto data=ReadOriginalPlayerData(ReadOriginalDatabasePackage(argv[2]));
        std::set<unsigned> ids;for(const auto& [id,d]:data.equipment.definitions){(void)d;ids.insert(id);}
        std::ofstream output(argv[3]);output<<ids.size()<<'\n';
        for(auto id:ids){const auto& d=data.equipment.definitions.at(id);output<<id<<' '<<d.type<<' '<<d.skill<<'\n';}
        output<<999999<<'\n';for(auto id:ids)output<<id<<'\n';
        for(auto id:{3558,3648,3558,3648,3558,3648,3558,3648}){Check(ids.contains(id));output<<id<<'\n';}
        Check(bool(output));return 0;
    }
    const bool actual=argc==4 && std::string_view(argv[1])=="--actual";Check(actual || argc==2);
    std::ifstream input(actual?argv[3]:argv[1]);Check(bool(input));
    EquipmentCatalog catalog;if(actual)catalog=ReadOriginalPlayerData(ReadOriginalDatabasePackage(argv[2])).equipment;
    unsigned count{};input>>count;
    for(unsigned i=0;i<count;++i){EquipmentDefinition d;input>>d.id>>d.type>>d.skill;
        if(actual){const auto& original=catalog.definitions.at(d.id);Check(original.type==d.type && original.skill==d.skill);}
        else{d.fields.push_back({"EA_NAME",2,std::string("independent text")});catalog.definitions.emplace(d.id,d);}
    }
    EquipmentInventory stock(catalog);unsigned id{};
    while(input>>id){
        const auto token=stock.Acquire(id);const auto sequence=token?stock.Instance(token).sequence:0;
        std::cout<<"{\"id\":"<<id<<",\"result\":"<<sequence<<",\"instances\":[";
        bool comma=false;for(const auto& item:stock.Instances()){if(comma)std::cout<<',';comma=true;std::cout<<'['<<item.sequence<<','<<item.definition<<','<<item.snapshot.type<<','<<item.snapshot.skill<<']';}
        std::cout<<"],\"recent\":[";comma=false;for(auto value:stock.Recent()){if(comma)std::cout<<',';comma=true;std::cout<<value;}
        std::set<unsigned> seen;for(const auto& [key,d]:catalog.definitions){(void)d;if(stock.Seen(key))seen.insert(key);}
        std::cout<<"],\"seen\":[";comma=false;for(auto key:seen){if(comma)std::cout<<',';comma=true;std::cout<<key;}
        std::cout<<"]}\n";
    }
    Check(input.eof());
    if(!stock.Instances().empty()){
        const auto snapshot=stock.Instances().front();catalog.definitions.at(snapshot.definition).fields.clear();
        Check(stock.Instances().front().snapshot.fields.size()==snapshot.snapshot.fields.size() && !snapshot.snapshot.fields.empty());
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
