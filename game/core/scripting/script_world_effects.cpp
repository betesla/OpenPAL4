#include "core/scripting/script_world_effects.h"
#include "core/scripting/script_effect_callbacks.h"
#include "core/effects/effect_handle.h"
#include <bit>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::logic_error(why);}
struct Runtime final:pal4::IScriptEffectRuntime {
 static constexpr unsigned group=1,manager=2,payload=0x100,text=0x200;
 EffectPlayback& playback;const ScriptEffectPlayerLookup& lookup;std::string_view name;
 std::optional<ScriptEffectPlayer> selected;
 Runtime(EffectPlayback& p,const ScriptEffectPlayerLookup& l,std::string_view n):playback(p),lookup(l),name(n){}
 unsigned EffectManager()override{return group;}
 unsigned PlayerManager()override{return manager;}
 unsigned PlayerByIndex(unsigned m,std::int32_t i)override{Require(m==manager,"foreign effect player manager");Require(bool(lookup),"script effect player lookup is unavailable");selected=lookup(i);if(selected)Require(selected->identity!=0,"effect player identity is missing");return selected?selected->identity:0;}
 unsigned ReadWord(unsigned a)override{Require(a==payload+4,"foreign script effect string payload");return text;}
 unsigned EmptyStringAddress()override{return text;}
 pal4::ScriptEffectHandle CreateAtCoordinates(unsigned g,unsigned n,const Point3& p,unsigned repeat,unsigned flag)override{
  Require(g==group&&n==text&&flag==0,"foreign script effect creation");
  const auto h=playback.CreateAt(name,p,std::bit_cast<std::int32_t>(repeat),false);return {h.id,h.system};
 }
 pal4::ScriptEffectHandle CreateAtAddress(unsigned g,unsigned n,unsigned address,unsigned repeat,unsigned flag)override{
  Require(selected&&address==selected->identity+0xacu,"foreign script effect position");
  return CreateAtCoordinates(g,n,selected->position,repeat,flag);
 }
 unsigned ResetHandle(pal4::ScriptEffectHandle& h)override{pal4::EffectSystemHandleWords words{h.first,h.second};pal4::EffectHandle::ResetThunk(words);h={words.id,words.system};return 0;}
 unsigned HandleScriptCallback(unsigned,std::int32_t)override{throw std::logic_error("screen effects use their existing service");}
 unsigned CleanupScriptCallback(unsigned)override{throw std::logic_error("screen effects use their existing service");}
 unsigned NpcManager()override{throw std::logic_error("NPC effect lookup is not bound");}
 unsigned FindNpc(unsigned,unsigned)override{throw std::logic_error("NPC effect lookup is not bound");}
};
}
void CreateScriptEffectAt(EffectPlayback& playback,std::string_view name,std::int32_t repeats,Point3 position){
 Runtime runtime(playback,{},name);
 (void)pal4::ScriptEffectCallbacks::Create(Runtime::payload,std::bit_cast<unsigned>(repeats),
     position[0],position[1],position[2],runtime);
}
void CreateScriptEffectOnPlayer(EffectPlayback& playback,const ScriptEffectPlayerLookup& lookup,std::string_view name,std::int32_t repeats,std::int32_t player){
 Runtime runtime(playback,lookup,name);(void)pal4::ScriptEffectCallbacks::CreateOnPlayer(Runtime::payload,std::bit_cast<unsigned>(repeats),player,runtime);
}
void CreateScriptEffectOnNpc(EffectPlayback& playback,const ScriptEffectNpcLookup& lookup,std::string_view name,std::int32_t repeats,std::string_view npc){
 Require(bool(lookup),"script effect NPC lookup is unavailable");
 const auto position=lookup(npc);if(!position)return;
 CreateScriptEffectAt(playback,name,repeats,*position);
}
}
