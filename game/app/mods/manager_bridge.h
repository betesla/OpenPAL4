#pragma once
namespace pal4::mods {
// Called once before player/launcher UI. On managed normal launch it binds the
// private branch's mod-root. On health launch validates and exits via caller.
// Throws on any invalid health/configuration input; never writes a receipt early.
bool HealthProbe(int argc,char** argv);
// Called on the game thread while the real physical provider is alive.
void UpdateManager();
}
