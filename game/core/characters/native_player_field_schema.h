#pragma once

#include "core/characters/native_player_basic_field_schema.h"
#include "core/scripting/script_binding_catalog.h"

#include <vector>

namespace pal4 {

class NativePlayerFieldSchema final {
public:
    [[nodiscard]] static std::vector<NativePlayerBasicField> Build();
    [[nodiscard]] static std::vector<ScriptBindingSpec> ScriptBindings();
};

}  // namespace pal4
