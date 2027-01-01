#include "dynamic_world.h"
#include "p0_bridge.h"
#include "core/mods/world_spawns.h"
#include "core/scene/arena.h"
#include "core/scene/application_states.h"
#include "core/session/game_session.h"
#include "core/saves/layer_namespaces.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>

namespace pal4::mods {
namespace {
using namespace portable;
using Json=nlohmann::json;
struct Rule:WorldSpawnRule {std::string owner,author,name;};
using Sources=std::map<std::string,std::pair<std::string,std::string>>;
struct Context {Sources sources;std::vector<Rule> rules;std::map<std::string,Json> states;std::uint64_t generation{},before{},revision{};std::vector<std::string> pending;bool reported{};};
thread_local Context state;
const records::Key key{"spawns"};
void check(bool condition,const char* message){if(!condition)throw std::invalid_argument(message);}
std::int64_t now(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
std::vector<Rule> parse(std::string_view text,const std::string& owner,const std::string& author){
 std::vector<Rule> out;
 for(const auto& entry:ParseWorldSpawns(text)){
  Rule rule;static_cast<WorldSpawnRule&>(rule)=entry;rule.owner=owner;rule.author=author;
  // Scene-local lookup alias only. Signatures and records use full identities;
  // StageWorldSpawns rejects a collision before any actor becomes live.
  std::uint64_t alias=14695981039346656037ULL;
  for(unsigned char c:owner+"/"+rule.id)alias=(alias^c)*1099511628211ULL;
  rule.name="wm_"+std::to_string(alias);out.push_back(std::move(rule));
 }
 return out;
}
LayerRegistry registry(const std::vector<Rule>& rules){LayerRegistry out;for(const auto& r:rules){
 auto [it,inserted]=out.emplace(r.owner,LayerBinding{r.author,1,[](std::string_view s){return s=="world-spawns:1";},{}});
 check(inserted||it->second.author==r.author,"spawn owner signer mismatch");}return out;}
std::string payload(const SaveLayer& layer){return {reinterpret_cast<const char*>(layer.payload.data()),layer.payload.size()};}
void persist(ChapterHost& host,const Rule& rule){
 const auto reg=registry(state.rules);const auto raw=state.states.at(rule.owner).dump();
 const auto span=std::as_bytes(std::span(raw));std::vector<std::byte> data(span.begin(),span.end());
 records::Put(host.save_layers,reg,key,{rule.owner,rule.author,"world-spawns:1",1,{},std::move(data)});
}
}
void StageWorldSpawns(ChapterHost& host,ArenaResources& arena){
 Context next;next.generation=host.scene_load_generation;next.revision=contentRevision;
 std::set<std::string> identities;
 const auto originalCount=arena.catalog.monsters.size();
 for(const auto& [path,content]:SelectedContent("rules/world/")){
  next.sources.emplace(path,std::pair{content.package+":"+content.author,content.text});
  for(auto rule:parse(content.text,content.package,content.author)){
   if(rule.world!=arena.description.world || rule.scene!=arena.description.scene)continue;
   check(identities.insert(rule.owner+"/"+rule.id).second,"duplicate world spawn identity");
   check(std::none_of(arena.catalog.monsters.begin(),arena.catalog.monsters.end(),[&](const auto& m){return m.name==rule.name;}),"world spawn name collision");
   const auto end=arena.catalog.monsters.begin()+static_cast<std::ptrdiff_t>(originalCount);
   auto source=std::find_if(arena.catalog.monsters.begin(),end,[&](const auto& m){return m.name==rule.source;});
   check(source!=end,"world spawn template not found in current scene");
   check(arena.catalog.monsters.size()<512,"too many scene monsters");
   auto instance=*source;instance.name=rule.name;instance.position=rule.position;
   host.trace<<"world.spawn.staged owner="<<rule.owner<<" id="<<rule.id<<" name="<<rule.name
             <<" template="<<rule.source<<" scene="<<rule.world<<"/"<<rule.scene
             <<" position="<<rule.position[0]<<","<<rule.position[1]<<","<<rule.position[2]<<std::endl;
   arena.catalog.monsters.push_back(std::move(instance));next.rules.push_back(std::move(rule));
  }
 }
 if(next.rules.empty()){state=std::move(next);return;}
 check(arena.catalog.monsters.size()<=512,"too many scene monsters");
 auto reg=registry(next.rules);auto mounted=records::Mount(host.save_layers,reg,key);
 for(const auto& [id,binding]:reg){
  check(!mounted.suspended.contains(id),"world spawn save layer suspended");
  Json entry=Json::object();if(mounted.active.contains(id)){
   entry=Json::parse(payload(mounted.active.at(id)));check(entry.is_object()&&entry.size()<=128,"invalid saved spawn state");
   for(const auto& [spawn,value]:entry.items()){
    check(value.is_number_integer(),"invalid saved spawn timer");
    const auto when=value.get<std::int64_t>();check(when>=0 && when<=now()+30LL*24*60*60*1000,"invalid saved spawn timer");
   }
  }
  next.states.emplace(id,std::move(entry));
 }
 state=std::move(next);
}
void WorldSpawnEncounter(std::string_view name,std::uint64_t combatSequence){
 const auto i=std::find_if(state.rules.begin(),state.rules.end(),[&](const auto& r){return r.name==name;});
 if(i!=state.rules.end()){
  if(state.pending.empty())state.before=combatSequence;
  if(state.before==combatSequence && std::find(state.pending.begin(),state.pending.end(),name)==state.pending.end())state.pending.emplace_back(name);
 }
}
void TickWorldSpawns(ChapterHost& host){
 if(!host.arena||!host.monster_gameplay||!host.application_states||state.rules.empty())return;
 const auto& desc=host.arena->description;
 if(state.rules.front().world!=desc.world || state.rules.front().scene!=desc.scene ||
    state.generation!=host.scene_load_generation)return;
 if(state.revision!=contentRevision){
  Sources current;
  for(const auto& [path,content]:SelectedContent("rules/world/"))
   current.emplace(path,std::pair{content.package+":"+content.author,content.text});
  if(current!=state.sources){
   for(const auto& rule:state.rules)if(host.monster_gameplay->GetVisible(rule.name))host.monster_gameplay->SetVisible(rule.name,false);
   state={};return;
  }
  state.revision=contentRevision;
 }
 auto combat=host.application_states->LastCombatResult();
 if(!state.pending.empty() && combat.sequence>state.before){
  host.trace<<"world.spawn.battle result="<<combat.result<<" sequence="<<combat.sequence
            <<" participants="<<state.pending.size()<<std::endl;
  for(const auto& name:state.pending){
   auto it=std::find_if(state.rules.begin(),state.rules.end(),[&](const auto& r){return r.name==name;});
   if(it!=state.rules.end() && combat.result==1 && !host.monster_gameplay->GetVisible(it->name)){
    auto previous=state.states.at(it->owner);
    state.states[it->owner][it->id]=now()+it->delay;
    try{persist(host,*it);}catch(...){state.states[it->owner]=std::move(previous);throw;}
    host.trace<<"world.spawn.defeated owner="<<it->owner<<" id="<<it->id<<std::endl;
   }
  }
  state.pending.clear();state.before=0;
 }
 if(host.application_states->CurrentStateId()!=1u)return;
 for(const auto& r:state.rules){
  auto& stored=state.states[r.owner];auto until=stored.value(r.id,std::int64_t(0));
  const bool want=r.allows(host.game_globals) && now()>=until;
  const bool current=host.monster_gameplay->GetVisible(r.name);
  if(!state.reported)host.trace<<"world.spawn.observe owner="<<r.owner<<" id="<<r.id<<" name="<<r.name
      <<" visible="<<current<<" desired="<<want<<" timer="<<until<<std::endl;
  if(want!=current){host.monster_gameplay->SetVisible(r.name,want);host.trace<<"world.spawn owner="<<r.owner<<" id="<<r.id<<" visible="<<want<<std::endl;}
 }
 state.reported=true;
}
void ResetWorldSpawns() noexcept {state={};}
}
