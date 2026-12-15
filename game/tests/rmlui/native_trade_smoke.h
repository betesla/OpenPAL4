#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// Real Q02 NPC Space -> original func5001 -> sell -> Scene/script return.
// The host positions the actual actor beside NPC4021 once after private Load.
// Does not seed a shop, start a substitute script or replace return callbacks.
class NativeTradeSmoke final {
public:
    explicit NativeTradeSmoke(std::filesystem::path);
    ~NativeTradeSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned,const std::function<void(const std::filesystem::path&)>&);
private:class Impl;std::unique_ptr<Impl> impl_;
};
}
