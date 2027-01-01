#pragma once
#include "core/mods/wardrobe.h"
#include <map>
#include <set>
#include <vector>
namespace pal4::mods::wardrobe::layers {
inline void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
// A controller can map a legacy resource-only package. New, independently
// signed authors can instead ship a bounded declaration for their own actor.
// It cannot grant any key, open a path or execute package code.
inline Json rule(const Library& library,const Json& policies,const std::string& owner,const std::string& actor){
 need(policies.is_object() && policies.size()<=256,"No active wardrobe controller");
 Json r;
 if(policies.contains(owner))r=policies.at(owner);
 else {
  const auto& pkg=library.at(owner);
  const auto key="wardrobe/component/"+actor;
  const auto& resources=pkg.manifest.at("resources");
  need(!pkg.verified_signer.empty() && resources.contains(key),"No component policy for this outfit");
  const auto path=resources.at(key).get<std::string>();
  need(portable_path(path) && path.starts_with("content/") && path.ends_with(".json"),"Invalid component member");
  const auto& data=pkg.files.at(path);
  need(!data.empty() && data.size()<=16384,"Invalid component size");
  r=Json::parse(data.begin(),data.end(),[](int depth,Json::parse_event_t,Json&){
      need(depth<6,"Component nesting exceeds budget");return true;
  });
  need(r.is_object() && r.at("schema")==1,"Unsupported component schema");
 }
 const auto& slot=r.at("slot").get_ref<const std::string&>();
 const auto hash=r.value("sha256",std::string{});
 need(r.at("actor")==actor && portable_path(slot) && slot.find('/')==slot.npos && slot!="body" && slot.size()<=64 &&
      slot.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==slot.npos &&
      (hash.empty() || (hash.size()==64 && hash.find_first_not_of("0123456789abcdef")==hash.npos)) &&
      r.at("group").is_string() && !r.at("group").get_ref<const std::string&>().empty() &&
      r.at("base").is_boolean() && r.at("geometry").is_array() && !r.at("geometry").empty() &&
      r.at("geometry").size()<=256 && r.at("resources").is_array() && r.at("resources").size()<=256,
      "Invalid wardrobe component policy");
 return r;
}
// All authorization comes from the existing grant + the current signed
// wardrobe controller. Saved part labels can never authorize an asset.
inline Json plan(const Library& library,const Json& selections,const Json& policies){
 using Group=std::map<std::string,std::set<std::string>>;
 std::map<std::string,Group> actors;
 std::map<std::string,std::string> plain;
 std::set<std::pair<std::string,std::string>> paths;
 need(selections.is_array() && selections.size()<=256,"Wardrobe selection budget");
 for(const auto& item:selections){
  const auto a=item.at("actor").get<std::string>(),owner=item.at("package").get<std::string>();
  const auto k=item.at("resource").get<std::string>(),prefix="actors/palactor/"+a+"/";
  need(k.starts_with(prefix),"Foreign wardrobe actor");
  const auto part=item.value("layer",std::string{});
  if(!item.contains("layer")){
   need(!actors.contains(a) && paths.emplace(a,k).second,"Conflicting legacy wardrobe selection");
   plain[a]=owner;continue;
  }
  const auto& r=rule(library,policies,owner,a);
  need(!plain.contains(a) && part==r.at("slot").get_ref<const std::string&>() &&
       actors[a][owner].insert(k).second,"Invalid component identity");
  if(k!=prefix+a+".dff")need(paths.emplace(a,k).second,"Conflicting component textures");
 }
 Json result=Json::object();
 for(const auto& [a,owners]:actors){
  need(owners.size()<=8,"Too many wardrobe layers");
  std::set<std::string> slots;
  std::set<int> meshes;
  const auto dff="actors/palactor/"+a+"/"+a+".dff";
  Json base=nullptr,extras=Json::array(),family=nullptr,shadow=nullptr;
  for(const auto& [owner,keys]:owners){
   const auto& r=rule(library,policies,owner,a);
   const auto& manifest=library.at(owner).manifest;
   const auto& original=manifest.at("originalActorShadow").at(a);
   need(original.is_object() && manifest.at("resources").contains(dff),
        "Component body is not the approved member");
   if(family.is_null()){family=r.at("group");shadow=original;}
   need(r.at("group")==family && shadow==original && slots.insert(r.at("slot").get<std::string>()).second,
        "Conflicting component group, skeleton or slot");
   need(keys.contains(dff) && keys.size()==r.at("resources").size() &&
        r.at("resources").get<std::set<std::string>>()==keys,"Incomplete component grant");
   for(const auto& k:keys){
    need(k==dff || k.ends_with(".png") || k.ends_with(".dds"),"Unexpected wardrobe component resource");
    const auto& payload=library.at(owner).files.at(manifest.at("resources").at(k).get<std::string>());
    need(payload.size()>=9 && payload.size()<=(32u<<20) && payload.starts_with("P4Z1"),"Invalid wardrobe component envelope");
   }
   for(const auto& v:r.at("geometry")){
    need(v.is_number_integer() && v>=0 && v<=4095 && meshes.insert(v.get<int>()).second,"Overlapping component geometry");
   }
   Json desc={{"owner",owner},{"slot",r.at("slot")},{"sha256",r.value("sha256",std::string{})},{"geometry",r.at("geometry")}};
   if(r.at("base").get<bool>()){need(base.is_null(),"Multiple base components");base=desc;}
   else extras.push_back(desc);
  }
  if(base.is_null()){
   need(extras.size()==1,"A base is required to combine attachments");
   base=extras.front();extras.clear();
  }
  result[a]={{"base",base},{"extras",extras}};
 }
 return result;
}
} // namespace pal4::mods::wardrobe::layers
