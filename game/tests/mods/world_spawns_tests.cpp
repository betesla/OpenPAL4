#include "core/mods/world_spawns.h"
#include <iostream>
#include <stdexcept>
int main(){
 try {
  using pal4::mods::ParseWorldSpawns;
  auto rows=ParseWorldSpawns(R"({"schema":1,"spawns":[{"id":"a","world":"M01","scene":"1","template":"m1","position":[1,2,3],"storyMin":10,"storyMax":20,"respawnMs":5000}]})");
  if(rows.size()!=1||rows[0].source!="m1"||rows[0].delay!=5000||rows[0].position[1]!=2)throw std::runtime_error("valid rule");
  auto condition=ParseWorldSpawns(R"({"schema":1,"spawns":[{"id":"b","world":"M01","scene":"1","template":"m1","position":[0,0,0],"when":[{"global":3,"min":2,"max":3}],"respawnMs":1500}]})").front();
  std::array<std::int32_t,48> flags{};
  if(condition.allows(flags))throw std::runtime_error("spawn gate bypass");
  flags[3]=2;
  if(!condition.allows(flags))throw std::runtime_error("spawn gate rejected");
  for(const char* bad:{R"({"schema":1,"spawns":[{"id":"a","world":"M01","scene":"1","template":"m1","position":[1,2,3],"respawnMs":0}]})",
                       R"({"schema":1,"spawns":[{"id":"../a","world":"M01","scene":"1","template":"m1","position":[1,2,3],"respawnMs":5000}]})"}){
   bool rejected=false;try{(void)ParseWorldSpawns(bad);}catch(const std::exception&){rejected=true;}if(!rejected)throw std::runtime_error("invalid rule accepted");
  }
  std::cout<<"PASS world spawn schema\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
