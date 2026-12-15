#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// The host bounds actor placement at the original entrance and innkeeper.
// All entry/interaction/choice/confirmation/dialogue inputs are ordinary keys
// or window messages. Production script owners run and resume original CSB.
class NativeInnSmoke final {
public:
    explicit NativeInnSmoke(std::filesystem::path);
    ~NativeInnSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned,const std::function<void(const std::filesystem::path&)>&);
private:class Impl;std::unique_ptr<Impl> impl_;
};
}
