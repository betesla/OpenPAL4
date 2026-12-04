#include "media/audio/openal_combat_listener.h"
#include "media/audio/openal_sound_3d.h"
namespace pal4::portable {
void OpenAlCombatListener::SetPosition(const std::array<float,3>& position){sound_.SetListenerPosition(position);}
}
