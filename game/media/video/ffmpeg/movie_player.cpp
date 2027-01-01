#include "movie_player.h"
#include <SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <ostream>
#include <stdexcept>

namespace pal4::ffmpeg {

MoviePlayer::MoviePlayer(const std::string& package, const std::string& member, bool audioEnabled)
    : decoder_(package, member), clockMs_(SDL_GetTicks64()), audioEnabled_(audioEnabled),
      syncMovie_(member.starts_with("movies/")&&member.ends_with(".mp4")) {}

MoviePlayer::~MoviePlayer() {
    // Unregister under SDL_mixer's device lock before freeing callback state.
    if (mixerAttached_) Mix_UnregisterEffect(MIX_CHANNEL_POST, MixMovie);
    if (audioStream_) SDL_FreeAudioStream(audioStream_);
    if (mixerOwned_) Mix_CloseAudio();
    if (audioInitialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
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
    AdvanceClock();
    std::lock_guard lock(audioMutex_);
    speed_ = speed;
    sampleClock_=false;
    mixTime_=0;
    if (audioStream_) SDL_FreeAudioStream(audioStream_);
    audioStream_ = nullptr;
    audioFlushed_ = false;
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
            player.playedSeconds_+=count*player.speed_/(4.*player.outputRate_);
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
            if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) throw std::runtime_error(SDL_GetError());
            audioInitialized_ = true;
            if (Mix_OpenAudio(48000, AUDIO_S16SYS, 2, 1024) < 0) throw std::runtime_error(Mix_GetError());
            mixerOwned_ = true;
            if (!Mix_QuerySpec(&outputRate_, &format, &channels)) throw std::runtime_error(Mix_GetError());
        }
        if (format != AUDIO_S16SYS || channels != 2 || outputRate_ <= 0)
            throw std::runtime_error("Bink requires stereo S16 mixer output");
        if (!Mix_RegisterEffect(MIX_CHANNEL_POST, MixMovie, nullptr, this))
            throw std::runtime_error(Mix_GetError());
        mixerAttached_ = true;
    }
    std::lock_guard lock(audioMutex_);
    if (!audioStream_) {
        if(syncMovie_){playedSeconds_=frame.time;sampleClock_=true;}
        audioStream_ = SDL_NewAudioStream(AUDIO_S16SYS, 2, static_cast<int>(std::lround(frame.sample_rate * speed_)),
                                         AUDIO_S16SYS, 2, outputRate_);
        if (!audioStream_) throw std::runtime_error(SDL_GetError());
    }
    if (SDL_AudioStreamPut(audioStream_, frame.bytes.data(), static_cast<int>(frame.bytes.size())) < 0)
        throw std::runtime_error(SDL_GetError());
}

void MoviePlayer::Poll(std::ostream& trace) {
    AdvanceClock();
    if (ended || paused_) return;
    try {
        for (unsigned count = 0; count < 12 && !eof_; ++count) {
            if(syncMovie_&&count&&SDL_GetTicks64()-clockMs_>=12)break;
            if (!next_) {
                MovieFrame frame{};
                if (!decoder_.Next(frame)) {
                    eof_ = true;
                    break;
                }
                if(frame.kind==MovieFrame::Kind::pending){
                    if(!loaded&&!sampleClock_)position=0.;
                    break;
                }
                next_ = std::move(frame);
            }
            const double lead=syncMovie_&&next_->kind==MovieFrame::Kind::audio ? .060 : 0.;
            if (next_->time > position+lead) break;
            if (next_->kind == MovieFrame::Kind::video) {
                if (image_) videoInterval_ = std::max(0.0, next_->time - image_->time);
                endTime_ = std::max(endTime_, next_->time + videoInterval_);
                image_ = std::move(next_);
                if (!loaded) {
                    loaded = true;
                    if(syncMovie_)trace<<"mounted movie ready backend="<<decoder_.Backend()<<" dimensions="
                                       <<image_->width<<"x"<<image_->height<<std::endl;
                    else trace << "Bink movie ready\n";
                }
            } else {
                QueueAudio(*next_);
                endTime_ = std::max(endTime_, next_->time + next_->bytes.size() / (4.0 * next_->sample_rate));
            }
            next_.reset();
        }
        ended = eof_ && position >= endTime_ && AudioDrained();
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
