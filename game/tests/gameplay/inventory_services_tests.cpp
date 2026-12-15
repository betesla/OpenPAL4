#include "core/inventory/inventory_services.h"
#include "core/session/game_services.h"
#include "core/resources/original_database.h"
#include "ui/game/tutorial_assets.h"
#include <sstream>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
void Check(bool ok){if(!ok)throw std::runtime_error("inventory service contract failed");}
int main(){try{
    const PropertyCatalog catalog{{1,{1,0,"test item"}},{2,{2,4,"second"}}};Inventory inventory(catalog);
    std::map<unsigned,std::string> text{{122,"learn %s"},{251,"gain %s x%d"},{252,"lose %s x%d"}};std::vector<std::string> notices,sounds;
    InventoryServices service(inventory,catalog,[&](auto key)->std::optional<std::string>{return text.at(key);},
        [&](auto value,float x,float y,float duration){Check(x==.5f && y==.15f && duration==1);notices.emplace_back(value);},
        [&](auto name,auto repeats){Check(repeats==1);sounds.emplace_back(name);});
    std::ostringstream trace;GameServices host(trace);
    host.add_property=[&](auto id,auto count,auto hint){service.Add(id,count,hint);};host.remove_property=[&](auto id,auto count,auto hint){service.Remove(id,count,hint);};
    ScriptGlobals globals{};ScriptStack stack(globals);stack.Compile("fixture","void Probe(){giAddProperty(1,3,true);giAddProperty(2,2,false);giDelProperty(1,1,true);}");
    Check(stack.Push("fixture","void Probe()",host).has_value() && stack.Tick(0)==ScriptState::finished);
    Check(stack.PopFinished());
    Check(inventory.Count(1)==2 && inventory.Count(2)==2 && notices==std::vector<std::string>{"gain test item x3","lose test item x1"} && sounds==std::vector<std::string>{"WA06","WA07"});
    service.Add(999,1,true);Check(notices.size()==2 && sounds.size()==2);
    service.Add(1,-2,true);Check(inventory.Count(1)==0 && notices.back()=="gain test item x-2");
    text[251]="%n";bool rejected=false;try{service.Add(1,1,true);}catch(const std::exception&){rejected=true;}Check(rejected && inventory.Count(1)==1);
    text[251]="gain %s x%d";service.Add(1,1,true);Check(inventory.Count(1)==2 && notices.back()=="gain test item x1"); // 异常清理文本buffer，不回滚原已发生的物品操作。
    const OriginalTable prescriptions{
        {{"ID",0u,{}},{"TYPE",0u,{}},{"PRA_NAME",0u,{}}},
        {{8157u,2u,std::string("recipe")}}};
    host.add_prescription=[&](auto id,auto hint){service.AddPrescription(prescriptions,id,hint);};
    const auto notice_count=notices.size();
    const auto sound_count=sounds.size();
    stack.Compile("recipes","void Probe(){giAddPrescription(8157,false);giAddPrescription(8157,true);giAddPrescription(-1,true);}");
    Check(stack.Push("recipes","void Probe()",host).has_value() && stack.Tick(0)==ScriptState::finished);
    Check(stack.PopFinished());
    Check(inventory.HasPrescription(2,8157) && !inventory.HasPrescription(0,8157) &&
          !inventory.HasPrescription(1,8157) && inventory.Count(8157)==0);
    Check(notices.size()==notice_count+1 && notices.back()=="learn recipe" &&
          sounds.size()==sound_count+1 && sounds.back()=="WA06");
    std::cout<<"original item service, script routing, hints, audio and cleanup contracts passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
