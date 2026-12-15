#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
class NativePuzzleStorySmoke final {
    class Impl;std::unique_ptr<Impl> impl_;
public:
    NativePuzzleStorySmoke();
    ~NativePuzzleStorySmoke();
    bool Observe(const NativeSmokeObservation&,unsigned,const std::filesystem::path&,
                 const std::function<void(const std::filesystem::path&)>&);
};
}
