#pragma once

#include "core/combat/physical_input.h"

#include <nlohmann/json.hpp>

namespace pal4 {

inline void to_json(nlohmann::json& out, const PhysicalRoll& r) {
    out = {{"lower", r.lower}, {"upper", r.upper}, {"sample", r.sample}};
}

inline void to_json(nlohmann::json& out, const PhysicalElement& e) {
    out = {{"stat", e.stat}, {"bonus", e.bonus}, {"scaling", e.scaling},
           {"attacker_element", e.attacker_element}, {"defender_element", e.defender_element},
           {"roll", e.roll}, {"actor_factor", e.actor_factor}};
}

inline void to_json(nlohmann::json& out, const PhysicalInput& p) {
    out = {{"attack_stat", p.attack_stat}, {"scaling", p.scaling},
           {"defense_stat", p.defense_stat}, {"roll", p.roll},
           {"actor_factor", p.actor_factor}, {"target_factor", p.target_factor},
           {"secondary_factor", p.secondary_factor}, {"reduction", p.reduction},
           {"apply_half", p.apply_half}, {"half", p.half}, {"bonus", p.bonus},
           {"elements", p.elements}};
}

}  // namespace pal4
