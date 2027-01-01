#pragma once
// Explicit semantic producer hints for one live dialogue only. No image-to-identity guessing.
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
namespace pal4::mods::dialogue {
using Json=nlohmann::json;
struct Hint {std::string kind,name;unsigned slot{};float offsetY{};};
inline Hint Parse(const Json& j){
 if(!j.is_object() || !j.contains("kind") || !j.at("kind").is_string())throw std::invalid_argument("invalid dialogue speaker");
 Hint h;h.kind=j.at("kind").get<std::string>();
 if(h.kind!="player" && h.kind!="npc" && h.kind!="object" && h.kind!="guest")throw std::invalid_argument("invalid dialogue speaker kind");
 for(auto it=j.begin();it!=j.end();++it)if(it.key()!="kind" && it.key()!="slot" && it.key()!="name" && it.key()!="offsetY")throw std::invalid_argument("unknown dialogue speaker field");
 if(h.kind=="player"){
  if(!j.contains("slot") || !j.at("slot").is_number_integer() || j.at("slot").get<int>()<0 || j.at("slot").get<int>()>31 || j.contains("name"))throw std::invalid_argument("invalid dialogue player slot");
  h.slot=j.at("slot").get<unsigned>();
 }else{
  if(!j.contains("name") || !j.at("name").is_string() || j.contains("slot"))throw std::invalid_argument("invalid dialogue entity name");
  h.name=j.at("name").get<std::string>();
  if(h.name.empty() || h.name.size()>128 || h.name.find("..")!=h.name.npos || h.name.find_first_of("/\\")!=h.name.npos)throw std::invalid_argument("invalid dialogue entity name");
  for(unsigned char c:h.name)if(c<32 || c==127)throw std::invalid_argument("invalid dialogue entity name");
 }
 if(j.contains("offsetY")){
  if(!j.at("offsetY").is_number())throw std::invalid_argument("invalid dialogue offset");
  h.offsetY=j.at("offsetY").get<float>();if(!std::isfinite(h.offsetY) || std::abs(h.offsetY)>200)throw std::invalid_argument("invalid dialogue offset");
 }
 return h;
}
struct Binding {Hint hint;const void* owner{};const void* scene{};const void* objects{};unsigned context{};std::uint64_t generation{},id{};std::string actorHandle;std::size_t objectIndex{};};
inline bool Current(const Binding& b,const void* scene,unsigned context,std::uint64_t generation,std::uint64_t id)noexcept{
 return b.scene==scene && b.context==context && b.generation==generation && b.id==id;
}
inline thread_local std::optional<Binding> binding;
inline void Release(const void* owner)noexcept{if(binding && binding->owner==owner)binding.reset();}
}
