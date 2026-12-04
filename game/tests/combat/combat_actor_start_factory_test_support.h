#pragma once
namespace pal4::portable {
class CombatActorStartFactory;class CombatStartOwner;class PlayerRoster;
// Call with the actual original-data roster after Start creates actors.
void VerifyCombatActorStartFactoryActive(CombatActorStartFactory&,CombatStartOwner&,const PlayerRoster&);
// Call after Leave and CombatStartOwner::RetireAfterLeave complete.
void VerifyCombatActorStartFactoryRetired(CombatActorStartFactory&,CombatStartOwner&);
}
