#pragma once
#include "core/effects/effect_playback.h"
#include <optional>
namespace pal4::portable {
struct ScriptEffectPlayer {std::uint32_t identity;Point3 position;};
using ScriptEffectPlayerLookup=std::function<std::optional<ScriptEffectPlayer>(std::int32_t)>;
using ScriptEffectNpcLookup=std::function<std::optional<Point3>(std::string_view)>;
// Borrows the actual scene group for this call; no retained actor/handle ownership.
void CreateScriptEffectAt(EffectPlayback&,std::string_view name,std::int32_t repeats,Point3 position);
void CreateScriptEffectOnPlayer(EffectPlayback&,const ScriptEffectPlayerLookup&,
    std::string_view name,std::int32_t repeats,std::int32_t player);
void CreateScriptEffectOnNpc(EffectPlayback&,const ScriptEffectNpcLookup&,
    std::string_view name,std::int32_t repeats,std::string_view npc);
}
