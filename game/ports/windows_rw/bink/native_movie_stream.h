#pragma once

#include "ports/windows_rw/bink/native_bink_decoder.h"
#include "ports/windows_rw/bink/native_bink_package_source.h"
#include "ports/windows_rw/bink/native_movie_frame_sink.h"

#include <string>
#include <string_view>
#include <vector>

namespace pal4 {

// Shared packed-movie transport. The caller owns music policy, script waits,
// page visibility and completion dispatch; this layer only produces frames.
// The sink and Miles driver must outlive an open stream.
class NativeMovieStream final {
public:
    enum class Completion { after_final_draw, original_window };
    NativeMovieStream(std::string original_root, INativeMovieFrameSink& sink);
    static void ValidateName(std::string_view movie_name);
    // A null driver selects video-only playback.
    void Open(std::string_view movie_name, void* digital_driver);
    void Close();
    void TogglePause();
    [[nodiscard]] bool Playing() const { return open_; }
    [[nodiscard]] bool Paused() const { return paused_; }
    // Script policy retains the final upload for one draw. Original window
    // policy tests the advanced frame number like BinkPlayer::UpdateAndRender.
    [[nodiscard]] bool Tick(bool obey_frame_clock = true,
                            Completion completion = Completion::after_final_draw);
    [[nodiscard]] bool FrameReady() const { return frame_ready_; }
    [[nodiscard]] NativeBinkFrameInfo FrameInfo() const { return decoder_.FrameInfo(); }

private:
    std::string root_;
    INativeMovieFrameSink& sink_;
    NativeBinkDecoder decoder_;
    NativeBinkPackageSource source_;
    std::vector<std::uint8_t> pixels_;
    bool open_{};
    bool finish_after_draw_{};
    bool frame_ready_{};
    bool paused_{};
};

} // namespace pal4
