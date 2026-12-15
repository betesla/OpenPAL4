#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
class NativeSmithSmoke final {
public:
    explicit NativeSmithSmoke(std::filesystem::path);
    ~NativeSmithSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned,const std::function<void(const std::filesystem::path&)>&);
private:class Impl;std::unique_ptr<Impl> impl_;
};
}
