#pragma once
#include <filesystem>
#include <functional>
#include <memory>
namespace pal4::rmlui::test {
struct NativeSmokeObservation;
// Ordinary-input archive gate. Implementation is separate from the application
// translation unit so test changes do not rebuild the entire native runtime.
class NativeStuntSmoke final {
public:
    explicit NativeStuntSmoke(std::filesystem::path output);
    ~NativeStuntSmoke();
    bool Observe(const NativeSmokeObservation&,unsigned frame,const std::function<void(const std::filesystem::path&)>& capture);
private:
    class Impl;std::unique_ptr<Impl> impl_;
};
}
