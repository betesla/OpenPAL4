#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
class NativeSceneJumpSmoke final {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    NativeSceneJumpSmoke();
    ~NativeSceneJumpSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned,const std::filesystem::path&,
                 const std::function<void(const std::filesystem::path&)>&);
};
}
