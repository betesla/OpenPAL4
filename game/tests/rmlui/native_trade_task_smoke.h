#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// Continues the actual NPC fixture through both original task choices.
// Sends input only; production script/state owners advance their own waits.
class NativeTradeTaskSmoke final {
public:
    explicit NativeTradeTaskSmoke(std::filesystem::path);
    ~NativeTradeTaskSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned,const std::function<void(const std::filesystem::path&)>&);
private:class Impl;std::unique_ptr<Impl> impl_;
};
}
