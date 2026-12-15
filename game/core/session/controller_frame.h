#pragma once
#include <cstdint>
namespace pal4 {struct PalActorControlState;}

namespace pal4::portable {
struct ChapterHost;
// Original giEnableSTS (0x5D8B40) and its 0x426B70 producer.
void EnableChapterStatus(ChapterHost&,std::int32_t mode);
void ApplyChapterStatusDamage(ChapterHost&,float percentage);
void StartChapterStatusDamage(ChapterHost&,float duration,float interval,float percentage);
bool PollChapterStatusMode(ChapterHost&);
// Consumes the actual controller input component and the selected player once.
// This is a component entry, not the complete 0x424750 frame adapter.
bool AdvanceChapterControllerInput(ChapterHost&,const std::uint32_t* component,
                                   std::uint32_t actor,float elapsed);
bool HandleChapterControllerInteraction(ChapterHost&,const pal4::PalActorControlState&,
                                        std::uint32_t actor,bool pressed);
void AdvanceChapterControllerStatus(ChapterHost&,float elapsed);
}
