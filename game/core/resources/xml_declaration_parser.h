#pragma once

#include "core/resources/xml_node_factory.h"

#include <array>
#include <cstdint>

namespace pal4 {

class XmlDeclarationParser final {
public:
    // IDA 0x5f3380.
    [[nodiscard]] static std::uint32_t Parse(
        std::uint32_t node, std::uint32_t source,
        std::array<std::uint32_t, 4>* position, int mode,
        IXmlNodeFactoryRuntime& runtime);
};

}  // namespace pal4
