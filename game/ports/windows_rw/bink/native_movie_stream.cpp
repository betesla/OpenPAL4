#include "ports/windows_rw/bink/native_movie_stream.h"

#include <stdexcept>
#include <utility>

namespace pal4 {

NativeMovieStream::NativeMovieStream(std::string original_root,
                                   INativeMovieFrameSink& sink)
    : root_(std::move(original_root)), sink_(sink),
      decoder_((root_ + "\\binkw32.dll").c_str()), source_(decoder_) {}

void NativeMovieStream::ValidateName(std::string_view name) {
    if (name.empty() || name.find_first_of("/\\:") != std::string_view::npos ||
        name == "." || name == "..")
        throw std::invalid_argument("invalid PAL4 movie member name");
}

void NativeMovieStream::Open(std::string_view movie_name, void* digital_driver) {
    ValidateName(movie_name);
    Close();
    try {
        if (!digital_driver)
            decoder_.ConfigureSilentPlayback();
        else if (!decoder_.ConfigureMilesSound(digital_driver))
            throw std::runtime_error("PAL4 Bink cannot use Miles sound: " + decoder_.LastError());
        const std::string name(movie_name);
        const auto first = root_ + "\\gamedata\\VideoA.cpk";
        const auto second = root_ + "\\gamedata\\VideoB.cpk";
        if (!source_.Open(first.c_str(), name.c_str()) &&
            !source_.Open(second.c_str(), name.c_str()) &&
            !decoder_.OpenFile((root_ + "\\gamedata\\VideoA\\" + name).c_str()) &&
            !decoder_.OpenFile((root_ + "\\gamedata\\VideoB\\" + name).c_str()))
            throw std::runtime_error("PAL4 movie cannot open: " + name + ": " + decoder_.LastError());
        const auto info = decoder_.FrameInfo();
        if (!info.width || !info.height || info.width > 4096u ||
            info.height > 4096u || !info.frame_count)
            throw std::runtime_error("PAL4 movie has invalid dimensions");
        pixels_.resize(static_cast<std::size_t>(info.width) * info.height * 4u);
        open_ = true;
    } catch (...) {
        Close();
        throw;
    }
}

void NativeMovieStream::Close() {
    source_.Close();
    pixels_.clear();
    open_ = false;
    finish_after_draw_ = false;
    frame_ready_ = false;
    paused_ = false;
}

void NativeMovieStream::TogglePause() {
    if (!open_) return;
    if (!decoder_.SetPaused(!paused_))
        throw std::runtime_error("PAL4 movie pause failed");
    paused_ = !paused_;
}

bool NativeMovieStream::Tick(bool obey_frame_clock, Completion completion) {
    if (!open_) return false;
    if (paused_) return false;
    if (finish_after_draw_) return true;
    if (obey_frame_clock && decoder_.WaitForFrame()) {
        const auto info = decoder_.FrameInfo();
        return completion == Completion::original_window && info.frame_number == info.frame_count;
    }
    if (!decoder_.DecodeFrame(pixels_))
        throw std::runtime_error("PAL4 movie frame decode failed");
    const auto info = decoder_.FrameInfo();
    if (!sink_.Upload(pixels_, info.width, info.height))
        throw std::runtime_error("PAL4 movie frame upload failed");
    frame_ready_ = true;
    if (info.frame_number == info.frame_count)
        finish_after_draw_ = true;
    else if (!decoder_.NextFrame())
        throw std::runtime_error("PAL4 movie frame advance failed");
    // BinkPlayer::UpdateAndRender uses BinkVideo::IsPlaying after NextFrame,
    // closing immediately when its frame number reaches the count. Script
    // state12 has its separate, existing after-final-upload completion latch.
    return completion == Completion::original_window &&
           decoder_.FrameInfo().frame_number == info.frame_count;
}

} // namespace pal4
