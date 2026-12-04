#include "software_movie_player.h"

#include "movie_stream.h"
#include <SDL.h>
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <mpv/render.h>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::sdl_game {
namespace {
std::uint64_t Ticks(){const auto value=SDL_GetPerformanceCounter(),frequency=SDL_GetPerformanceFrequency();return value/frequency*1000+(value%frequency)*1000/frequency;}
void Check(int result, const char* operation) {
    if (result < 0) throw std::runtime_error(std::string(operation) + ": " + mpv_error_string(result));
}

std::unique_ptr<MovieStream> OpenOriginal(const std::filesystem::path& gameData, std::string member) {
    auto path = portable::ResolveOriginalPath(gameData / "videoa.cpk");
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("original videoa.cpk is missing");
    portable::PackageReader package(stream);
    if (!package.Find(member)) member = "VideoA\\" + member;
    const auto entry = package.Find(member);
    if (!entry) throw std::runtime_error("original movie member is missing: " + member);
    if (entry->codec == 1 && !entry->encryption) return std::make_unique<MovieStream>(path.string(), member);
    return std::make_unique<MovieStream>(package.Read(member, 512u * 1024u * 1024u));
}
}

struct SoftwareMoviePlayer::Impl {
    std::unique_ptr<MovieStream> source;
    std::ostream& trace;
    std::uint64_t started = Ticks();
    mpv_handle* decoder{};
    mpv_render_context* render{};
    Status status{};
    std::vector<std::uint8_t> pixels;

    Impl(std::unique_ptr<MovieStream> source, std::string_view audioBackend, std::ostream& trace)
        : source(std::move(source)), trace(trace), decoder(mpv_create()) {
        if (!decoder) throw std::runtime_error("mpv allocation failed");
        try {
            Check(mpv_set_option_string(decoder, "config", "no"), "mpv config");
            Check(mpv_set_option_string(decoder, "terminal", "no"), "mpv terminal");
            if (!audioBackend.empty())
                Check(mpv_set_option_string(decoder, "ao", std::string(audioBackend).c_str()), "mpv audio");
            Check(mpv_set_option_string(decoder, "vo", "libmpv"), "mpv video");
            Check(mpv_set_option_string(decoder, "hwdec", "no"), "mpv software decoding");
            Check(mpv_request_log_messages(decoder, "info"), "mpv log subscription");
            const auto gamepad = mpv_set_option_string(decoder, "input-gamepad", "no");
            if (gamepad != MPV_ERROR_OPTION_NOT_FOUND) Check(gamepad, "mpv gamepad");
            Check(mpv_initialize(decoder), "mpv initialize");
            this->source->Bind(decoder);
            const char* api = MPV_RENDER_API_TYPE_SW;
            mpv_render_param parameters[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(api)},
                                             {MPV_RENDER_PARAM_INVALID, nullptr}};
            Check(mpv_render_context_create(&render, decoder, parameters), "mpv software context");
            Check(mpv_set_property_string(decoder, "loop-file", "no"), "media loop");
            const char* load[] = {"loadfile", "pal4cpk://movie", nullptr};
            Check(mpv_command(decoder, load), "media load");
        } catch (...) {
            Close();
            throw;
        }
    }
    ~Impl() { Close(); }

    void Close() noexcept {
        if (render) mpv_render_context_free(render);
        if (decoder) mpv_terminate_destroy(decoder);
    }

    void Poll() {
        for (unsigned i = 0; i < 64u; ++i) {
            const auto* event = mpv_wait_event(decoder, 0.0);
            if (event->event_id == MPV_EVENT_NONE) break;
            if (event->event_id == MPV_EVENT_LOG_MESSAGE) {
                const auto* log = static_cast<mpv_event_log_message*>(event->data);
                trace << "mpv [" << log->prefix << "] " << log->text << std::flush;
            } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
                status.loaded = true;
                trace << "movie ready ms=" << Ticks() - started << std::endl;
            } else if (event->event_id == MPV_EVENT_END_FILE) {
                const auto* end = static_cast<mpv_event_end_file*>(event->data);
                status.ended = true;
                status.error = end->reason == MPV_END_FILE_REASON_EOF ? 0
                    : end->error ? end->error : MPV_ERROR_GENERIC;
            }
        }
        if (status.loaded && !status.ended)
            (void)mpv_get_property(decoder, "time-pos", MPV_FORMAT_DOUBLE, &status.position);
    }
};

SoftwareMoviePlayer::SoftwareMoviePlayer(const std::filesystem::path& gameData, std::string_view member,
                                         std::string_view audioBackend, std::ostream& trace)
    : impl_(std::make_unique<Impl>(OpenOriginal(gameData, std::string(member)), audioBackend, trace)) {}
SoftwareMoviePlayer::~SoftwareMoviePlayer() = default;
void SoftwareMoviePlayer::Poll() { impl_->Poll(); }
void SoftwareMoviePlayer::Pause(bool paused) {
    int flag = paused ? 1 : 0;
    Check(mpv_set_property(impl_->decoder, "pause", MPV_FORMAT_FLAG, &flag), "media pause");
}
SoftwareMoviePlayer::Status SoftwareMoviePlayer::State() const noexcept { return impl_->status; }

bool SoftwareMoviePlayer::DrawRgba(int width, int height, const FrameSink& sink) {
    if (width <= 0 || height <= 0 || !sink ||
        std::size_t(width) > std::numeric_limits<std::size_t>::max() / std::size_t(height) / 4u)
        throw std::invalid_argument("invalid software movie target");
    auto& player = *impl_;
    if (!player.status.loaded || player.status.ended) return false;
    const auto stride = std::size_t(width) * 4u;
    auto writableStride = stride;
    player.pixels.resize(stride * std::size_t(height));
    int size[] = {width, height};
    char format[] = "rgb0";
    mpv_render_param parameters[] = {{MPV_RENDER_PARAM_SW_SIZE, size}, {MPV_RENDER_PARAM_SW_FORMAT, format},
        {MPV_RENDER_PARAM_SW_STRIDE, &writableStride}, {MPV_RENDER_PARAM_SW_POINTER, player.pixels.data()},
        {MPV_RENDER_PARAM_INVALID, nullptr}};
    (void)mpv_render_context_update(player.render);
    Check(mpv_render_context_render(player.render, parameters), "mpv software render");
    for (std::size_t i = 3; i < player.pixels.size(); i += 4u) player.pixels[i] = 255u;
    sink(player.pixels, width, height);
    mpv_render_context_report_swap(player.render);
    ++player.status.frames;
    return true;
}
}
