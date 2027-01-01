#include "core/mods/dialogue_observation.h"
#include <stdexcept>
using namespace pal4::mods::dialogue;
void check(bool ok){if(!ok)throw std::runtime_error("dialogue observation test failed");}
int main(){
 const auto player=Parse(Json{{"kind","player"},{"slot",2},{"offsetY",57}});
 check(player.kind=="player" && player.slot==2 && player.offsetY==57);
 auto npc=Parse(Json{{"kind","npc"},{"name","npc_4041"}});check(npc.name=="npc_4041");
 auto guest=Parse(Json{{"kind","guest"},{"name","role_1"}});check(guest.kind=="guest");
 auto object=Parse(Json{{"kind","object"},{"name","MO001"}});check(object.kind=="object");
 auto reject=[](const Json& j){try{(void)Parse(j);return false;}catch(const std::exception&){return true;}};
 check(reject(Json{{"kind","player"},{"slot",-1}}));
 check(reject(Json{{"kind","player"},{"slot",1},{"name","npc"}}));
 check(reject(Json{{"kind","object"},{"name","../evil"}}));
 check(reject(Json{{"kind","npc"},{"name","valid"},{"offsetY",201}}));
 check(reject(Json{{"kind","npc"},{"name","valid"},{"portrait","guess"}}));
 int owner=0,other=0,scene=0;binding=Binding{};binding->owner=&owner;binding->scene=&scene;binding->context=4;binding->generation=5;binding->id=6;
 check(Current(*binding,&scene,4,5,6));check(!Current(*binding,&other,4,5,6));check(!Current(*binding,&scene,5,5,6));check(!Current(*binding,&scene,4,5,7));Release(&other);check(bool(binding));Release(&owner);check(!binding);
}
