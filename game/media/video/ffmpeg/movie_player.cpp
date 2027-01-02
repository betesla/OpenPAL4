#include "movie_player.h"
#include <SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <ostream>
#include <stdexcept>

namespace pal4::ffmpeg {

namespace {
// Bink is software-decoded on mobile CPUs (~35 ms per 800x600 frame on HarmonyOS).
// Decode ahead on a dedicated thread so the presentation loop never stalls on a
// burst of packets; bound the queue to keep memory and skip latency in check.
constexpr std::size_t kMaxQueuedBytes = 16u * 1024u * 1024u;
constexpr std::size_t kMaxQueuedFrames = 16u;
}

MoviePlayer::MoviePlayer(const std::string& package, const std::string& member, bool audioEnabled)
    : decoder_(package, member), clockMs_(SDL_GetTicks64()), audioEnabled_(audioEnabled),
      syncMovie_(member.starts_with("movies/")&&member.ends_with(".mp4")) {
    decodeThread_ = std::thread([this] { DecodeLoop(); });
}

MoviePlayer::~MoviePlayer() {
    {
        std::lock_guard lock(queueMutex_);
        stopDecoder_ = true;
    }
    queueCv_.notify_all();
    if (decodeThread_.joinable()) decodeThread_.join();
    // Unregister under SDL_mixer's device lock before freeing callback state.
    if (mixerAttached_) Mix_UnregisterEffect(MIX_CHANNEL_POST, MixMovie);
    if (audioStream_) SDL_FreeAudioStream(audioStream_);
#ifndef PAL4_OHOS
    if (mixerOwned_) Mix_CloseAudio();
    if (audioInitialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
#endif
}

void MoviePlayer::AdvanceClock() {
    const auto now = SDL_GetTicks64();
    if (!paused_){
        const double next=position+(now-clockMs_)*speed_/1000.0;
        if(syncMovie_&&audioEnabled_&&!eof_){
            std::lock_guard lock(audioMutex_);
            // Follow samples actually consumed by the mixer. The wall clock
            // remains the fallback on silent starts/temporary underruns.
            position=sampleClock_&&mixTime_&&now>=mixTime_&&now-mixTime_<80
                ?std::max(position,playedSeconds_):next;
        }else position=next;
    }
    clockMs_ = now;
}

void MoviePlayer::Pause(bool paused) {
    AdvanceClock();
    std::lock_guard lock(audioMutex_);
    paused_ = paused;
}

void MoviePlayer::SetSpeed(double speed) {
    if (speed <= 0.0 || speed == speed_) return;
    AdvanceClock();
    std::lock_guard lock(audioMutex_);
    sampleClock_=false;
    mixTime_=0;
    speed_ = speed;
    // Frame timestamps are absolute media times, so playback speed only changes
    // how fast the presentation clock advances. Keep decoded frames queued to
    // avoid dropping audio/video on mid-movie speed changes; the existing
    // SDL_AudioStream keeps its old input rate until drained, and QueueAudio()
    // rebuilds it at the new rate once empty.
}

void MoviePlayer::DecodeLoop() {
    try {
        // Keep scratch.bytes allocated across frames so the decoder writes into
        // warm memory instead of mapping a fresh ~1 MB buffer every frame.
        MovieFrame scratch;
        for (;;) {
            if (!decoder_.Next(scratch)) {
                std::lock_guard lock(queueMutex_);
                decodeEof_ = true;
                queueCv_.notify_all();
                return;
            }
            // A MediaCodec poll without output isn't an empty audio frame.
            if(scratch.kind==MovieFrame::Kind::pending){
                if(std::lock_guard lock(queueMutex_);stopDecoder_)return;
                SDL_Delay(1);
                continue;
            }
            std::unique_lock lock(queueMutex_);
            // An empty queue must accept a single oversized frame, otherwise a
            // 4K RGBA frame (~31.6 MiB) larger than kMaxQueuedBytes would leave
            // the decoder waiting forever on a full-size cutscene.
            queueCv_.wait(lock, [&] {
                return stopDecoder_ || queue_.empty() ||
                       (queue_.size() < kMaxQueuedFrames &&
                        queuedBytes_ + scratch.bytes.size() <= kMaxQueuedBytes);
            });
            if (stopDecoder_) return;
            queuedBytes_ += scratch.bytes.size();
            queue_.push_back(std::move(scratch));
            if (!bufferPool_.empty()) {
                scratch.bytes = std::move(bufferPool_.back());
                bufferPool_.pop_back();
            }
            lock.unlock();
            queueCv_.notify_one();
        }
    } catch (const std::exception& failure) {
        std::lock_guard lock(queueMutex_);
        decodeError_ = failure.what();
        decodeEof_ = true;
        queueCv_.notify_all();
    }
}

void SDLCALL MoviePlayer::MixMovie(int,void* output,int size,void* context) {
    auto& player = *static_cast<MoviePlayer*>(context);
    std::lock_guard lock(player.audioMutex_);
    if (player.paused_ || !player.audioStream_) return;
    auto* dest = static_cast<Uint8*>(output);
    Uint8 chunk[4096];
    while (size > 0) {
        const int count = SDL_AudioStreamGet(player.audioStream_, chunk, std::min(size,4096));
        if (count <= 0) break;
        SDL_MixAudioFormat(dest, chunk, AUDIO_S16SYS, count, SDL_MIX_MAXVOLUME);
        if(player.syncMovie_&&player.outputRate_>0){
            player.playedSeconds_+=count*player.audioStreamSpeed_/(4.*player.outputRate_);
            player.mixTime_=SDL_GetTicks64();
        }
        dest += count;
        size -= count;
    }
}

bool MoviePlayer::AudioDrained() {
    std::lock_guard lock(audioMutex_);
    if (!audioStream_) return true;
    if (!audioFlushed_) {
        if (SDL_AudioStreamFlush(audioStream_) < 0) throw std::runtime_error(SDL_GetError());
        audioFlushed_ = true;
    }
    return SDL_AudioStreamAvailable(audioStream_) == 0;
}

void MoviePlayer::QueueAudio(const MovieFrame& frame) {
    if (!audioEnabled_ || frame.bytes.empty()) return;
    if (!mixerAttached_) {
        // Android can expose a single output. Game audio stays open (muted)
        // during Bink playback; standalone playback may need its own mixer.
        Uint16 format{};
        int channels{};
        if (!Mix_QuerySpec(&outputRate_, &format, &channels)) {
#ifndef PAL4_OHOS
            if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) throw std::runtime_error(SDL_GetError());
            audioInitialized_ = true;
            if (Mix_OpenAudio(48000, AUDIO_S16SYS, 2, 1024) < 0) throw std::runtime_error(Mix_GetError());
            mixerOwned_ = true;
            if (!Mix_QuerySpec(&outputRate_, &format, &channels)) throw std::runtime_error(Mix_GetError());
#else
            throw std::runtime_error("Bink requires the persistent SDL mixer");
#endif
        }
        if (format != AUDIO_S16SYS || channels != 2 || outputRate_ <= 0)
            throw std::runtime_error("Bink requires stereo S16 mixer output");
        if (!Mix_RegisterEffect(MIX_CHANNEL_POST, MixMovie, nullptr, this))
            throw std::runtime_error(Mix_GetError());
        mixerAttached_ = true;
    }
    std::lock_guard lock(audioMutex_);
    // Rebuild the resampler for the new speed only after the old stream has
    // drained, so queued audio stays aligned and no decoded frames are lost.
    if (!audioStream_ ||
        (audioStreamSpeed_ != speed_ && SDL_AudioStreamAvailable(audioStream_) == 0)) {
        if (audioStream_) SDL_FreeAudioStream(audioStream_);
        audioStream_ = SDL_NewAudioStream(AUDIO_S16SYS, 2, static_cast<int>(std::lround(frame.sample_rate * speed_)),
                                         AUDIO_S16SYS, 2, outputRate_);
        if (!audioStream_) throw std::runtime_error(SDL_GetError());
        audioStreamSpeed_ = speed_;
        audioFlushed_ = false;
    }
    if(syncMovie_ && !sampleClock_){playedSeconds_=frame.time;sampleClock_=true;}
    if (SDL_AudioStreamPut(audioStream_, frame.bytes.data(), static_cast<int>(frame.bytes.size())) < 0)
        throw std::runtime_error(SDL_GetError());
}

void MoviePlayer::Poll(std::ostream& trace) {
    AdvanceClock();
    if (ended || paused_) return;
    try {
        std::unique_lock lock(queueMutex_);
        std::vector<std::vector<std::uint8_t>> recycled;
        for (unsigned count = 0; count < 12 && !eof_; ++count) {
            if (queue_.empty()) {
                if (!decodeError_.empty()) throw std::runtime_error(decodeError_);
                if (decodeEof_) {
                    eof_ = true;
                    break;
                }
                if(syncMovie_ && !loaded && !sampleClock_)position=0.;
                break; // Let the presentation loop continue while the decoder catches up.
            }
            if(syncMovie_ && count && SDL_GetTicks64()-clockMs_>=12)break;
            const double lead=syncMovie_&&queue_.front().kind==MovieFrame::Kind::audio ? .060 : 0.;
            if (queue_.front().time > position+lead) break;
            MovieFrame frame = std::move(queue_.front());
            queuedBytes_ -= frame.bytes.size();
            queue_.pop_front();
            lock.unlock();
            queueCv_.notify_one();
            if (frame.kind == MovieFrame::Kind::video) {
                if (image_) videoInterval_ = std::max(0.0, frame.time - image_->time);
                endTime_ = std::max(endTime_, frame.time + videoInterval_);
                if (!loaded) {
                    image_ = std::move(frame);
                    loaded = true;
                    if(syncMovie_)trace<<"mounted movie ready backend="<<decoder_.Backend()<<" dimensions="
                                       <<image_->width<<"x"<<image_->height<<std::endl;
                    else trace << "Bink movie ready\n";
                } else {
                    // Swap the whole frame so the previous display buffer is
                    // handed back to the pool instead of being freed.
                    std::swap(*image_, frame);
                    recycled.push_back(std::move(frame.bytes));
                }
            } else {
                QueueAudio(frame);
                endTime_ = std::max(endTime_, frame.time + frame.bytes.size() / (4.0 * frame.sample_rate));
                if (frame.bytes.size() >= 65536) recycled.push_back(std::move(frame.bytes));
            }
            lock.lock();
        }
        // queueMutex_ is still held by `lock` here; return consumed buffers
        // to the pool without re-locking.
        if (!recycled.empty()) {
            for (auto& buffer : recycled) {
                if (bufferPool_.size() >= kMaxQueuedFrames + 2) break;
                bufferPool_.push_back(std::move(buffer));
            }
        }
        ended = eof_ && queue_.empty() && position >= endTime_ && AudioDrained();
    } catch (const std::exception& failure) {
        error = failure.what();
        ended = true;
    }
}

void MoviePlayer::Draw(const std::function<void(std::span<const std::uint8_t>, int, int)>& sink) {
    if (!image_) return;
    sink(image_->bytes, image_->width, image_->height);
    ++frames;
}

} // namespace pal4::ffmpeg
