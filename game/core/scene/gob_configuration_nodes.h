#pragma once

#include <cstdint>
#include <string_view>

namespace pal4 {
// Shared tails of the GOB model initializers. These nodes belong to the actual
// object configuration before a scene record replaces it through XML loading.
class GobConfigurationNodes final {
public:
    static constexpr std::string_view kMachine = "PAL4_GameObject-machine";
    static constexpr std::string_view kFloat = "PAL4_GAMEOBJECT_float";
    static constexpr std::string_view kSound = "PAL4-GameObject-sound";
    static constexpr std::string_view kClimb = "PAL4_GameObject-climb";
    static constexpr std::string_view kAction = "PAL4_GameObject-action";
    static constexpr std::string_view kGetItem = "PAL4_GameObject-getItem";
    static constexpr std::string_view kEffect = "PAL4_GameObject-effect";
    static constexpr std::string_view kObstacle = "PAL4_GameObject-obstacle";

    template<class Runtime>
    static std::uint32_t Recreate(std::uint32_t parameters,
                                 std::string_view name, Runtime& runtime) {
        const auto old = runtime.FindXmlChild(parameters, name);
        if (old) runtime.RemoveXmlChild(parameters, old);
        return runtime.CreateXmlChild(parameters, name);
    }

    template<class Runtime>
    static void Machine(std::uint32_t parameters, Runtime& runtime) {
        const auto node = Recreate(parameters, kMachine, runtime);
        for (int index = 0; index < 5; ++index)
            (void)runtime.CreateXmlChild(node, "PAL4_GameObject-machine-condition");
    }

    template<class Runtime>
    static void InitializeDerived(std::uint32_t type, std::uint32_t parameters,
                                  Runtime& runtime) {
        // LocalFloat and Obstacle first initialize their Machine base.
        if (type == 2u || type == 5u || type == 10u) Machine(parameters, runtime);
        std::string_view section;
        switch (type) {
        case 2u: section = kFloat; break;
        case 3u: section = kSound; break;
        case 4u: section = kClimb; break;
        case 6u: section = kAction; break;
        case 7u: section = kGetItem; break;
        case 8u: section = kEffect; break;
        case 10u: section = kObstacle; break;
        default: return;
        }
        (void)Recreate(parameters, section, runtime);
    }
};
} // namespace pal4
