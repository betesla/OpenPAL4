#include "ports/windows_rw/bink/native_background_music_runtime.h"

#include "ports/windows_rw/bink/native_miles_music_stream.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <cmath>
#include <bit>

namespace pal4 {
namespace {

constexpr std::string_view kMusicDirectory = "gamedata\\Music\\";

[[noreturn]] void MissingMusicScript() {
    throw std::logic_error("PAL4 music.csb initializer is not bound");
}

}  // namespace

NativeBackgroundMusicRuntime::NativeBackgroundMusicRuntime(
    std::filesystem::path game_root, NativeMilesDigitalDriver& driver,
    NativeMilesMusicStream& opening_stream)
    : game_root_(std::move(game_root)), driver_(driver),
      opening_stream_(opening_stream) {}

NativeBackgroundMusicRuntime::~NativeBackgroundMusicRuntime() = default;
std::vector<NativeMilesMusicStream*> NativeBackgroundMusicRuntime::Streams() {
    std::vector<NativeMilesMusicStream*> result{&opening_stream_};
    for (auto& [handle, stream] : streams_) result.push_back(stream.get());
    return result;
}
void NativeBackgroundMusicRuntime::SetVolume(float value) {
    if (!std::isfinite(value) || value < 0.0f || value > 1.0f)
        throw std::invalid_argument("background music volume");
    volume_ = value;
    for (auto* stream : Streams()) stream->SetVolume(value);
}

void NativeBackgroundMusicRuntime::BindScriptInitializer(
    std::function<void(std::string_view, BackgroundMusicPlayer&)> callback) {
    script_initializer_ = std::move(callback);
}

void NativeBackgroundMusicRuntime::Update(float seconds) {
    opening_stream_.Update(seconds);
    for (auto it = streams_.begin(); it != streams_.end();) {
        it->second->Update(seconds);
        if (it->second->Active())
            ++it;
        else
            it = streams_.erase(it);
    }
}

std::string_view NativeBackgroundMusicRuntime::DefaultTrack() { return {}; }
void NativeBackgroundMusicRuntime::InitializeScript() {
    if (!script_initializer_) MissingMusicScript();
}
std::uint32_t NativeBackgroundMusicRuntime::CreateInterpreter(
    const std::string_view entry, const std::string_view script_name,
    const std::string_view script_path) {
    if (!script_initializer_) MissingMusicScript();
    if (entry != "BGMIniter" ||
        script_path != "gamedata\\editData\\script\\music.csb" ||
        script_name.empty() || !pending_script_name_.empty())
        throw std::invalid_argument("PAL4 music initializer request");
    pending_script_name_ = script_name;
    return 1u;
}
bool NativeBackgroundMusicRuntime::ExecuteInterpreter(
    const std::uint32_t interpreter, BackgroundMusicPlayer& player) {
    if (interpreter != 1u || pending_script_name_.empty() ||
        !script_initializer_)
        throw std::logic_error("PAL4 music interpreter is unavailable");
    script_initializer_(pending_script_name_, player);
    return false;
}
void NativeBackgroundMusicRuntime::HandleException(
    const std::uint32_t interpreter) {
    if (interpreter != 1u) MissingMusicScript();
}
void NativeBackgroundMusicRuntime::ReleaseException(
    const std::uint32_t interpreter) {
    if (interpreter != 1u) MissingMusicScript();
}
void NativeBackgroundMusicRuntime::CleanupScripts() {
    pending_script_name_.clear();
}
std::string_view NativeBackgroundMusicRuntime::MusicDirectory() {
    return kMusicDirectory;
}

std::uint32_t NativeBackgroundMusicRuntime::PlaySound(
    std::string_view full_path, bool restore, bool on_script_finish) {
    if (!full_path.starts_with(kMusicDirectory))
        throw std::invalid_argument("PAL4 music path is outside Music");
    if (restore && on_script_finish)
        throw std::logic_error(
            "PAL4 one-shot music completion callback is not bound");
    auto stream = std::make_unique<NativeMilesMusicStream>(game_root_, driver_);
    stream->SetVolume(volume_);
    const auto track = full_path.substr(kMusicDirectory.size());
    if (!stream->Open(track, restore ? 1u : 0u))
        throw std::runtime_error("PAL4 music stream cannot open: " +
                                 stream->LastError());
    const auto handle = next_handle_++;
    streams_.emplace(handle, std::move(stream));
    return handle;
}

std::uint32_t NativeBackgroundMusicRuntime::FadeInAudio(
    std::uint32_t handle, float seconds) {
    auto* stream = Find(handle);
    return stream && stream->FadeIn(seconds) ? 1u : 0u;
}
std::uint32_t NativeBackgroundMusicRuntime::FadeOutAudio(
    std::uint32_t handle, float seconds) {
    auto* stream = Find(handle);
    return stream && stream->FadeOut(seconds) ? 1u : 0u;
}
std::uint32_t NativeBackgroundMusicRuntime::StopAudioImmediately(
    std::uint32_t handle) {
    auto* stream = Find(handle);
    if (!stream || !stream->Active()) return 0u;
    stream->Stop();
    return 1u;
}
bool NativeBackgroundMusicRuntime::IsAudioActive(std::uint32_t handle) {
    auto* stream = Find(handle);
    return stream && stream->Active();
}
std::uint8_t NativeBackgroundMusicRuntime::PauseAudio(std::uint32_t handle) {
    auto* stream = Find(handle);
    return stream && stream->Pause() ? 1u : 0u;
}
std::uint32_t NativeBackgroundMusicRuntime::SetAudioProperty(
    std::uint32_t handle, std::uint32_t bits) {
    auto* stream=Find(handle);
    if(!stream) return 0u;
    stream->SetCompletionThreshold(std::bit_cast<float>(bits));
    return bits;
}
std::uint8_t NativeBackgroundMusicRuntime::SavedTextAssignmentResult(
    std::string_view, bool) { return 1u; }
std::uint32_t NativeBackgroundMusicRuntime::CleanupTemporaryText() {
    return 0u;
}
std::uint32_t NativeBackgroundMusicRuntime::CleanupTemporaryPath() {
    return 0u;
}

NativeMilesMusicStream* NativeBackgroundMusicRuntime::Find(
    std::uint32_t handle) {
    if (handle == kOpeningHandle) return &opening_stream_;
    const auto it = streams_.find(handle);
    return it == streams_.end() ? nullptr : it->second.get();
}

}  // namespace pal4
