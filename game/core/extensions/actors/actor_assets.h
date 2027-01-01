#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <string>
#include <utility>
#include <vector>

namespace pal4::mods {
// Optional bridge installed by the chapter host. Archive-only tools link
// the arena without the VK host and keep their original CPK behaviour.
using ActorReader = std::optional<std::vector<std::uint8_t>> (*)(std::string_view);
inline thread_local ActorReader readActorPayload{};
// Empty means normal overlay. Nonempty authorizes only verified original CPK member.
using OriginalShadow = std::pair<std::string,std::string> (*)(std::string_view);
inline thread_local OriginalShadow originalActorShadow{};
inline bool originalActorCompatible(std::string_view bodyExpected,std::string_view shadowExpected,
    std::string_view bodyActual,std::string_view shadowActual,
    const std::vector<std::uint32_t>& originalHierarchy,const std::vector<std::uint32_t>& selectedHierarchy) {
    return bodyExpected.size()==64 && shadowExpected.size()==64 && bodyExpected==bodyActual &&
           shadowExpected==shadowActual && !originalHierarchy.empty() && originalHierarchy==selectedHierarchy;
}
}
