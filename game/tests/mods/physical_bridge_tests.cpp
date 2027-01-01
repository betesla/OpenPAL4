#include "core/combat/physical_input.h"
#include "core/combat/physical_provider.h"

#include <functional>
#include <iostream>
#include <stdexcept>

namespace pal4::mods {
void CheckPhysicalVectors(const std::function<CombatDamagePair(const PhysicalInput&)>& evaluate);
}

// Exercise the same engine ABI as the VK player (including its JSON round trip).
int main() try {
    auto app = pal4::AcquirePhysicalProvider();
    auto provider = pal4::AcquirePhysicalProvider();
    if (app != provider) throw std::runtime_error("battle initialized a second provider");
    std::weak_ptr<pal4::IPhysicalDamageProvider> lifetime = app;
    pal4::mods::CheckPhysicalVectors([&](const pal4::PhysicalInput& sample) {
        provider->Begin();
        auto damage = provider->Evaluate(sample);
        provider->End(true);
        return damage;
    });
    provider.reset();
    app.reset();
    if (!lifetime.expired()) throw std::runtime_error("provider outlived the player");
    std::cout << "516 physical vectors passed through the native engine bridge\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
