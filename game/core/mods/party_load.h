#pragma once
#include "mods.h"
#include "party.h"

namespace pal4::mods {
Party LoadParty(const Json& lock, const Library& library);
} // namespace pal4::mods
