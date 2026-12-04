#pragma once
#include "diagnostics/comparison_game_heap_trace.h"
#include "diagnostics/comparison_random_call_trace.h"

namespace pal4 {
// Invoke only for a verified, currently executing task owner. The reader is
// supplied at the native/injected boundary; no target pointer is dereferenced.
// Heap ordinals count completed outer calls, not serialized simulation events.
template<class Reader>
void CaptureTaskRandomProvenance(ComparisonRandomCallTrace::Record& record,
                                ComparisonGameHeapTrace& heap, Reader read) {
    if (!record.owner || !heap.TaskLifetimeEnabled()) return;
    const auto vtable = read(record.owner);
    if (vtable != 0x84aea8u && vtable != 0x84abe0u) return;
    record.owner_vtable = vtable;
    record.owner_target = read(record.owner + 64u);
    record.heap_completed = heap.Completed();
}
} // namespace pal4
