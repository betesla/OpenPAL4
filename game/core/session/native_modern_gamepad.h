#pragma once
#include "core/session/modern_gamepad_input.h"
#include <filesystem>
#include <memory>
#include <string>
namespace pal4 {
class IModernGamepadDevice {
public:
    virtual ~IModernGamepadDevice()=default;
    virtual modern::Sample Poll()=0;
    virtual void Close() noexcept=0;
    virtual const char* Backend() const noexcept=0;
};
std::unique_ptr<IModernGamepadDevice> CreateModernGamepadDevice();
// Game-thread service. Comparison lock is immutable and bypasses settings,
// devices, synthesized input and movement even if the player presses F10.
class NativeModernGamepad final {
public:
    NativeModernGamepad(std::filesystem::path root,bool allowed,
        std::unique_ptr<IModernGamepadDevice> device=nullptr);
    ~NativeModernGamepad();
    bool Toggle();
    modern::Output Tick(bool focused,modern::Context,std::uint32_t now);
    bool Enabled()const noexcept{return enabled_;}
    bool Locked()const noexcept{return !allowed_;}
    const modern::Output& State()const noexcept{return state_;}
    std::uint64_t Polls()const noexcept{return polls_;}
    const char* Backend()const noexcept;
    modern::AnalogOptions AnalogSettings()const noexcept{return analog_;}
    void SetAnalogSettings(modern::AnalogOptions);
private:
    void SaveSettings()const;
    void Publish(bool event=true)const;
    std::filesystem::path root_;
    bool allowed_{},enabled_{};
    modern::Input input_;
    modern::Output state_;
    std::unique_ptr<IModernGamepadDevice> device_;
    std::uint64_t polls_{};
    bool focused_{};
    modern::Sample last_sample_{};
    modern::Context last_context_{};
    std::uint32_t next_status_{};
    modern::AnalogOptions analog_;
};
} // namespace pal4
