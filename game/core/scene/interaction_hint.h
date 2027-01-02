#pragma once
namespace pal4::portable {
// Descriptive only; never an action or a cached target. Values shared with VirtualPadLayout.
enum class InteractionHint { generic=0, talk=1, gather=2, operate=3, climb=4, save=5 };
}
