#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// Independent opt-in game-flow probe; no UI backend or game service owns it.
class NativeCombatDefeatSmoke final {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    NativeCombatDefeatSmoke();
    ~NativeCombatDefeatSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned frame,const std::filesystem::path& output,
                 const std::function<void(const std::filesystem::path&)>& capture);
};
}
