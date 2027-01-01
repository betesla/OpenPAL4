#pragma once
#include "core/characters/growth_rules.h"

namespace growth_test {
using pal4::mods::rules::Input;
using pal4::mods::rules::Output;
struct Scope {
    pal4::mods::rules::Dispatcher prior = pal4::mods::rules::dispatch;
    explicit Scope(decltype(prior.decide) decide) {
        pal4::mods::rules::dispatch = {
            [](std::string_view api) noexcept { return api=="pal4.rules.growth"; },
            decide};
    }
    ~Scope() { pal4::mods::rules::dispatch = prior; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};
}
