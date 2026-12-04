#pragma once
#include <iosfwd>
namespace pal4::portable {
struct ActorRuntimeState;
struct ActorNativeState;
struct ActorRenderStats;
// Diagnostic only: emits captured numeric words without sampling, seeking,
// normalizing or retaining a native graphics owner. Call capture on its thread.
void WriteActorPoseReport(std::ostream&,const ActorRuntimeState&);
void WriteActorFrustumReport(std::ostream&,const ActorNativeState&);
void WriteActorRenderWorkReport(std::ostream&,const ActorRenderStats&);
}
