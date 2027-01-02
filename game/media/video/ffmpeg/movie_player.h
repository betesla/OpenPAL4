#pragma once

#include "bink_decoder.h"

#include <SDL.h>
#include <condition_variable>
#include <deque>
#include <functional>
#include <iosfwd>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <vector>

namespace pal4::ffmpeg {

class MoviePlayer {
public:
    MoviePlayer(const std::string& package, const std::string& member, bool audioEnabled);
    ~MoviePlayer();
    void Pause(bool paused);
    void SetSpeed(double speed);
    void Poll(std::ostream& trace);
    void Draw(const std::function<void(std::span<const std::uint8_t>, int, int)>& sink);

    bool loaded = false;
    bool ended = false;
    std::string error;
    unsigned frames = 0;
    double position = 0.0;

private:
    void QueueAudio(const MovieFrame& frame);
    static void SDLCALL MixMovie(int,void*,int,void*);
    bool AudioDrained();
    void AdvanceClock();
    void DecodeLoop();
    BinkDecoder decoder_;
    std::thread decodeThread_;
    std::mutex queueMutex_;
    std::condition_variable queueCv_;
    std::deque<MovieFrame> queue_;
    // Large RGBA frame buffers are mmap-backed on OHOS; recycling them avoids
    // a 1 MB mmap/munmap pair (and page-fault storm) on every video frame.
    std::vector<std::vector<std::uint8_t>> bufferPool_;
    std::size_t queuedBytes_ = 0;
    bool stopDecoder_ = false;
    bool decodeEof_ = false;
    std::string decodeError_;
    std::optional<MovieFrame> image_;
    std::mutex audioMutex_;
    SDL_AudioStream* audioStream_ = nullptr;
    double audioStreamSpeed_ = 1.0;
    int outputRate_ = 0;
    bool mixerOwned_ = false;
    bool mixerAttached_ = false;
    bool audioFlushed_ = false;
    std::uint64_t clockMs_;
    double speed_ = 1.0;
    double endTime_ = 0.0;
    double videoInterval_ = 0.0;
    bool audioEnabled_;
    bool audioInitialized_ = false;
    bool paused_ = false;
    bool eof_ = false;
    bool syncMovie_{},sampleClock_{};
    double playedSeconds_{};
    std::uint64_t mixTime_{};
};

} // namespace pal4::ffmpeg
