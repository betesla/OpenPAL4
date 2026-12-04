#pragma once
#include <array>
#include <cstdint>

namespace pal4 {
// A copied context: fatal handlers never follow game-owner pointers.
struct NativeCrashContext {
    std::uint64_t frame{};
    std::uint32_t selected_state{},camera{},combat_state{};
    std::int32_t story{},loaded_save_slot{-1};
    std::array<char,32> world{},area{},phase{};
};
class NativeCrashReporter final {
public:
    explicit NativeCrashReporter(const char* config_path=nullptr,
                                 const wchar_t* writable_root=nullptr) noexcept;
    ~NativeCrashReporter();
    NativeCrashReporter(const NativeCrashReporter&)=delete;
    NativeCrashReporter& operator=(const NativeCrashReporter&)=delete;
    static void Observe(const NativeCrashContext&) noexcept;
    static void Input(std::uint32_t message,std::uint32_t key,std::uint32_t coordinates) noexcept;
    static void Failure(const char* kind,const char* reason,const char* file="",unsigned line=0) noexcept;
private:
    void* previous_{};
};
} // namespace pal4
