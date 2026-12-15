#pragma once

#include "core/resources/binary_xml_config.h"

#include <bit>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {

inline constexpr std::string_view kObstacleConfigSection = "PAL4_GameObject-obstacle";

struct SceneObstacleConfig {
    bool self_visible{};
    float immediate_damage{};
    float launch_min{},launch_max{};
    bool timed_status{};
    float status_duration{},status_interval{},status_damage{};
    float suction{},thrust{};
    bool apply_forward{};
    std::string_view launch_name,launch_effect;
};

inline SceneObstacleConfig ReadSceneObstacleConfig(const BinaryXmlNode& node) {
    if (node.name != kObstacleConfigSection) throw std::invalid_argument("expected original Obstacle config");
    const auto number = [&](std::string_view key, float fallback) {
        const auto* value = node.FindAttribute(key);
        return value ? value->ToFloat(fallback) : fallback;
    };
    const auto integer = [&](std::string_view key, std::int32_t fallback) {
        const auto* value = node.FindAttribute(key);
        return value ? std::bit_cast<std::int32_t>(value->ToInt(std::bit_cast<std::uint32_t>(fallback))) : fallback;
    };
    const auto text = [&](std::string_view key) -> std::string_view {
        const auto* value = node.FindAttribute(key);
        if (!value) return {};
        const auto* result = std::get_if<std::string>(&value->value);
        if (!result) throw std::invalid_argument("invalid original Obstacle text");
        return *result;
    };
    const auto effect = integer("PAL4_GameObject-obstacle_effType",0);
    if(effect < 0 || effect > 2) throw std::invalid_argument("unsupported original Obstacle effect type");
    const auto damage = effect == 1 ? number("PAL4_GameObject-obstacle_effHurt",0.f) : 0.f;
    if (!std::isfinite(damage)) throw std::invalid_argument("invalid original Obstacle damage");
    const auto minimum=number("CSTR_GAMEOBJECT_obstacle_launch_tMin",0.f);
    const auto maximum=number("CSTR_GAMEOBJECT_obstacle_launch_tMax",1.f);
    if(!std::isfinite(minimum) || !std::isfinite(maximum))
        throw std::invalid_argument("invalid original Obstacle launch bounds");
    const auto status_duration=effect==2?number("PAL4_GameObject-obstacle_effTime",0.f):0.f;
    const auto status_interval=effect==2?number("PAL4_GameObject-obstacle_effDuration",0.f):0.f;
    const auto status_damage=effect==2?number("PAL4_GameObject-obstacle_effHurt",0.f):0.f;
    if(effect==2 && (!std::isfinite(status_duration) || !std::isfinite(status_interval) || !std::isfinite(status_damage) || status_duration<0.f || status_interval<0.f))
        throw std::invalid_argument("invalid original Obstacle timed status");
    const auto suction=number("PAL4_GameObject-obstacle_suction",0.f);
    const auto thrust=number("PAL4_GameObject-obstacle_thrust",0.f);
    if(!std::isfinite(suction) || !std::isfinite(thrust))
        throw std::invalid_argument("invalid original Obstacle force");
    return {integer("PAL4_GameObject-obstacle_selfvisible",1) != 0, damage, minimum, maximum,
            effect==2, status_duration, status_interval, status_damage, suction, thrust,
            integer("PAL4_GAMEOBJECT_obstacle_applyDirect",0) != 0,
            text("CSTR_GAMEOBJECT_obstacle_launch_name"),text("CSTR_GAMEOBJECT_obstacle_launchEff")};
}

} // namespace pal4::portable
