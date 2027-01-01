#pragma once
#include <filesystem>
#include <string>

namespace pal4::portable {class ScriptStack;}
namespace pal4::mods {
// Caller owns the active configuration. A busy stack defers installation until
// a later cold root. The chapter host refuses a missing signed policy.
bool InstallStoryRules(portable::ScriptStack&,const std::filesystem::path& scriptArchive);
// Local, isolated verification only; executes no live camera or inventory service.
std::string ReplayStoryRules(const std::filesystem::path& scriptArchive);
}
