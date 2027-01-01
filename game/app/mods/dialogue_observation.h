#pragma once
#include "app/mods/actor_snapshot.h"
#include "core/mods/dialogue_observation.h"
#include "core/session/game_session.h"
#include "core/scene/scene_objects.h"
#include "core/scene/world.h"
#include "ui/game/dialog.h"
namespace pal4::mods::dialogue {
// Caller declares a referent, but cannot create an identity merely by name:
// resolve one current, visible, unambiguous entity and bind this exact dialog.
inline bool PublishUnchecked(portable::ChapterHost& h,const void* owner,const Hint& hint){
 Release(owner);
 if(!owner || !h.dialog || !h.dialog->Visible() || !h.arena)return false;
 auto page=h.dialog->PageStatus();Binding candidate{hint,owner,h.arena.get(),h.scene_objects.get(),h.context_generation,page.generation,page.id,{},{}};
 if(hint.kind=="object"){
  if(!h.scene_objects)return false;auto objects=h.scene_objects->States();unsigned hits=0;bool drawable=false;
  for(std::size_t i=0;i<objects.size();++i){const auto& o=objects[i];
   if(o.name==hint.name && o.active){++hits;if(o.visible && o.world_attached){candidate.objectIndex=i;drawable=true;}}}
  if(hits!=1 || !drawable)return false;
 }else{
  auto snap=actors::snapshot(h);unsigned hits=0;
  // A truncated list cannot establish uniqueness by a name.
  if(hint.kind!="player" && snap.value("truncated",false))return false;
  for(const auto& a:snap.at("actors")){
   if(a.value("kind",std::string{})!=hint.kind)continue;
   if(hint.kind=="player" ? a.value("slot",999u)!=hint.slot : a.value("role",std::string{})!=hint.name)continue;
   ++hits;if(a.value("visible",false))candidate.actorHandle=a.at("handle").get<std::string>();
  }
  if(hits!=1 || candidate.actorHandle.empty())return false;
 }
 binding=std::move(candidate);return true;
}
inline bool Publish(portable::ChapterHost& h,const void* owner,const Hint& hint)noexcept{
 try{return PublishUnchecked(h,owner,hint);}catch(...){Release(owner);return false;}
}
inline void Enrich(portable::ChapterHost& h,Json& snap){
 Json view={{"schema",1},{"visible",bool(h.dialog && h.dialog->Visible())},
  {"portrait",nullptr},{"speaker",nullptr},{"identitySource","unavailable"},
  {"camera",nullptr},{"occlusion",nullptr}};
 if(view.at("visible").get<bool>()){
  const auto portrait=snap.value("speaker",std::string{});if(!portrait.empty())view["portrait"]=portrait;
 }
 if(h.game_camera && snap.contains("target")){
  view["camera"]={{"source","game-camera.pose.target"},{"kind","point"},{"position",snap.at("target")},{"entity",nullptr}};
  if(snap.contains("blocked") && h.controller.Initialized() && h.controller.State().actor){
   auto origin=h.players.Slots().at(*h.controller.State().actor).position;origin[1]+=65;
   view["occlusion"]={{"source","world.segment"},{"blocked",snap.at("blocked")},{"dynamicObjects",false},{"from",origin},{"to",snap.at("target")},{"target","camera"}};
  }
 }
 if(binding){
  auto& b=*binding;
  if(!h.dialog || !h.dialog->Visible() || !h.arena || h.arena.get()!=b.scene || h.context_generation!=b.context){binding.reset();}
  else {
   const auto page=h.dialog->PageStatus();
   if(!Current(b,h.arena.get(),h.context_generation,page.generation,page.id))binding.reset();
   else {
    Json speaker=nullptr;
    if(b.hint.kind=="object" && h.scene_objects && h.scene_objects.get()==b.objects){auto objects=h.scene_objects->States();
     if(b.objectIndex<objects.size()){const auto& o=objects[b.objectIndex];
      if(o.name==b.hint.name && o.active && o.visible && o.world_attached){auto pos=o.position;pos[1]+=b.hint.offsetY;speaker={{"kind","object"},{"name",o.name},{"position",pos}};}}}
    else if(b.hint.kind!="object")for(const auto& a:snap.at("actors"))if(a.value("visible",false) && a.value("handle",std::string{})==b.actorHandle){
     auto pos=a.at("position").get<actors::Point>();pos[1]+=b.hint.offsetY;speaker={{"kind",b.hint.kind},{"handle",b.actorHandle},{"position",pos}};break;}
    if(speaker.is_null())binding.reset();
    else {view["speaker"]=speaker;view["identitySource"]="explicit-story";
     if(h.controller.Initialized() && h.controller.State().actor){auto origin=h.players.Slots().at(*h.controller.State().actor).position;origin[1]+=65;
      auto target=speaker.at("position").get<actors::Point>();
      view["occlusion"]={{"source","world.segment"},{"blocked",portable::WorldSegmentBlocked(h.DisplayedScene(),origin,target)},{"dynamicObjects",false},{"from",origin},{"to",target},{"target","speaker"}};}}
   }
  }
 }
 snap["dialogueObservation"]=std::move(view);
}
}
