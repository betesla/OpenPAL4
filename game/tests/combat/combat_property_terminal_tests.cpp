#include "core/combat/combat_property_terminal.h"
#include "core/resources/original_database.h"
#include <stdexcept>
#include <vector>
using namespace pal4::portable;
static void Check(bool v){if(!v)throw std::runtime_error("Property terminal regression");}
int main(){
 OriginalDatabaseCatalogs db;for(const auto* name:{"ID","TARGET","PA_ATTACHED_SKILL","AI_CMD_TYPE"})db.property_table.fields.push_back({name,1u,std::uint32_t{}});
 db.property_table.rows.push_back({std::uint32_t{3069},std::uint32_t{3},std::uint32_t{17080},std::uint32_t{1}});CombatPropertyCatalog cat(db);auto* record=cat.Find(3069);Check(record && record->skill==17080 && record->target==3 && !cat.Find(1));
 std::vector<std::uint32_t> order,recipients;CombatPropertyServices s;
 s.use=[&](auto a,auto id,auto b){Check(a==1 && id==3069 && b==2);order.push_back(1);};
 s.consume=[&](auto id){Check(id==3069);order.push_back(2);};s.available=[](auto){return true;};s.eligible=[](auto id){return id!=3;};s.actor_kind=[](auto){return 1u;};s.group=[](auto){return std::vector<std::uint32_t>{2,3,4};};
 s.receive=[&](auto t,auto a,auto id){Check(a==1 && id==3069);recipients.push_back(t);order.push_back(3);};s.skill=[&](auto a,auto id,auto t){Check(a==1 && id==17080 && (t==2 || t==4));order.push_back(4);};
 s.scale=[](auto){return std::array<float,3>{1,1,1};};s.create_effect=[](auto){return pal4::PropertyTaskEffectHandle{};};s.release_effect=[](auto&){};s.scale_effect=[](auto,auto){};s.wounded=[](auto,auto){};s.effect_busy=[](auto){return false;};
 CombatPropertyTerminal terminal(*record,1,2,s);terminal.Process();Check(terminal.Complete());Check((order==std::vector<std::uint32_t>{1,2,3,4,3,4}) && (recipients==std::vector<std::uint32_t>{2,4}));
 bool rejected=false;try{terminal.Process();}catch(const std::logic_error&){rejected=true;}Check(rejected);
}
