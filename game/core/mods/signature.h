#pragma once
#include "mods.h"

namespace pal4::mods {
// Detached Ed25519 signature over original bytes, never reserialized JSON.
void verify_signed_bytes(const Json& trust, const std::string& id,
                         std::string_view content, std::string_view signature);
}
