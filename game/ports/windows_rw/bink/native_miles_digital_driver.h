#pragma once

#include <string>

namespace pal4 {

class NativeMilesDigitalDriver final {
public:
    enum class OpenPolicy { require_device, allow_silent_playback };
    explicit NativeMilesDigitalDriver(const std::string& original_root);
    ~NativeMilesDigitalDriver();
    NativeMilesDigitalDriver(const NativeMilesDigitalDriver&) = delete;
    NativeMilesDigitalDriver& operator=(const NativeMilesDigitalDriver&) = delete;

    [[nodiscard]] bool Open(OpenPolicy policy = OpenPolicy::require_device);
    void SetMasterVolume(float level);
    [[nodiscard]] float MasterVolume() const;
    void Close();
    [[nodiscard]] void* Handle() const { return driver_; }
    [[nodiscard]] bool Silent() const { return silent_; }
    [[nodiscard]] void* Library() const { return library_; }
    [[nodiscard]] std::string LastError() const;

private:
    std::string redist_directory_;
    void* library_{};
    void* driver_{};
    void* set_redist_directory_{};
    void* startup_{};
    void* shutdown_{};
    void* open_driver_{};
    void* close_driver_{};
    void* set_master_volume_{};
    void* master_volume_{};
    void* last_error_{};
    std::string open_error_;
    bool started_{};
    bool silent_{};
};

}  // namespace pal4
