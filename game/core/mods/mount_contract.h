#pragma once
#include "mods.h"

namespace pal4::mods {
// Validate selected panels against the same lock used by the VM. No handler
// runs during preview, and disabled packages do not contribute controls.
void ValidatePanels(const Json& lock, const Library& library);
void ValidateExtensions(const Json& lock, const Library& library);
void ValidateAction(const Json& lock, const Library& library,
                    const std::string& owner, const std::string& handler);
}
