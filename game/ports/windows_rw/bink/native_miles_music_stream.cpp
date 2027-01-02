#include "ports/windows_rw/bink/native_miles_music_stream.h"

#include "media/audio/audio_stream.h"
#include "media/audio/music_asset.h"
#include "ports/windows_rw/bink/native_miles_digital_driver.h"
#include "core/resources/native_package_archive.h"
#include "core/resources/package_name_crc.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

static_assert(sizeof(void*) == sizeof(std::uint32_t));

namespace pal4 {
namespace {

template <class T>
std::uint32_t Address(T* value) {
    return reinterpret_cast<std::uint32_t>(value);
}

template <class T>
T* Pointer(std::uint32_t value) {
    return reinterpret_cast<T*>(value);
}

void* Export(void* library, const char* name) {
    void* result = reinterpret_cast<void*>(
        GetProcAddress(static_cast<HMODULE>(library), name));
    if (!result)
        throw std::runtime_error(std::string("Missing Miles export: ") + name);
    return result;
}

using OpenStream = void* (__stdcall*)(void*, const char*, int);
using StreamCommand = void (__stdcall*)(void*);
using PauseStream = void (__stdcall*)(void*, int);
using SetStreamLevelsFn = void (__stdcall*)(void*, float, float);
using ReadVolume = void (__stdcall*)(void*, float*, float*);
using MilesStreamStatus = int (__stdcall*)(void*);
using MilesStreamMilliseconds = void (__stdcall*)(void*, int*, int*);
using SetLoopCount = void (__stdcall*)(void*, int);

struct PackedBuffer {
    std::vector<std::uint8_t> bytes;
};

}  // namespace

class NativeMilesMusicStream::Impl final : public IAudioStreamOpenRuntime,
                                           public IAudioStreamPauseRuntime,
                                           public IAudioStreamUpdateRuntime {
public:
    Impl(std::filesystem::path root, NativeMilesDigitalDriver& driver)
        : root_(std::move(root)), driver_(driver),
          open_stream_(Export(driver.Library(), "_AIL_open_stream@12")),
          start_stream_(Export(driver.Library(), "_AIL_start_stream@4")),
          close_stream_(Export(driver.Library(), "_AIL_close_stream@4")),
          pause_stream_(Export(driver.Library(), "_AIL_pause_stream@8")),
          set_volume_(Export(driver.Library(),
                             "_AIL_set_stream_volume_levels@12")),
          read_volume_(Export(driver.Library(),
                              "_AIL_stream_volume_levels@12")),
          stream_status_(Export(driver.Library(), "_AIL_stream_status@4")),
          stream_ms_(Export(driver.Library(),
                            "_AIL_stream_ms_position@12")),
          set_loop_(Export(driver.Library(),
                           "_AIL_set_stream_loop_count@8")) {
        crc_.InitializeTable();
        (void)AudioStream::Initialize(
            stream_, 0u, 0u, static_cast<IAudioStreamOpenRuntime&>(*this));
    }

    ~Impl() override {
        Stop();
        (void)archive_.Close();
    }

    bool Open(std::string_view track, unsigned loop_count) {
        last_error_.clear();
        if (track.empty() || track.find_first_of("/\\:") !=
                                 std::string_view::npos ||
            track.size() < 5u || track.substr(track.size() - 4u) != ".mp3" ||
            (!driver_.Handle() && !driver_.Silent())) {
            last_error_ = "invalid music track or closed Miles driver";
            return false;
        }
        Stop();
        if (driver_.Silent()) {
            silent_active_ = true;
            // A finite track has no samples to play. Retire it on update,
            // while a looping track remains selected until stopped or faded.
            if (loop_count != 0u) silent_stop_after_ = 0.0f;
            return true;
        }
        const auto path = std::string("gamedata\\Music\\") +
            std::string(track);
        AudioOpenDevice device{};
        device.miles_driver = Address(driver_.Handle());
        const auto result = AudioStream::Open(
            stream_, path.c_str(), &device, loop_count, *this);
        if (result == 0u) return true;
        if (stream_.temp_file != 0u) {
            (void)CloseTempFile(stream_.temp_file);
            stream_.temp_file = 0u;
        }
        if (last_error_.empty())
            last_error_ = result == 2u ? "Miles cannot open music stream: " +
                driver_.LastError() : "music device is unavailable";
        Stop();
        return false;
    }

    bool Pause() {
        if (silent_active_) return true;
        return stream_.stream != 0u && AudioStream::Pause(stream_, *this) != 0u;
    }
    bool Resume() {
        if (silent_active_) return true;
        return stream_.stream != 0u && AudioStream::Resume(stream_, *this) != 0u;
    }
    bool FadeIn(float seconds) {
        if (silent_active_) return seconds > 0.0001f;
        if (stream_.stream == 0u || !(seconds > 0.0001f)) return false;
        (void)AudioStream::FadeIn(stream_, seconds, *this);
        return true;
    }
    bool FadeOut(float seconds) {
        if (silent_active_ && seconds > 0.0001f) {
            silent_stop_after_ = seconds;
            return true;
        }
        if (stream_.stream == 0u || !(seconds > 0.0001f)) return false;
        (void)AudioStream::FadeOut(stream_, seconds, *this);
        return true;
    }
    void Update(float seconds) {
        if (silent_active_ && silent_stop_after_ && seconds > 0.0f) {
            *silent_stop_after_ -= seconds;
            if (*silent_stop_after_ <= 0.0f) Stop();
        }
        if (seconds > 0.0f) (void)AudioStream::Update(stream_, seconds, *this);
    }
    void Stop() {
        silent_active_ = false;
        silent_stop_after_.reset();
        (void)AudioStream::Release(
            stream_, static_cast<IAudioStreamOpenRuntime&>(*this));
        if (stream_.temp_file != 0u) {
            (void)CloseTempFile(stream_.temp_file);
            stream_.temp_file = 0u;
        }
    }
    bool Active() const { return silent_active_ || AudioStream::IsActive(stream_); }
    void SetCompletionThreshold(float seconds) {
        stream_.remaining_threshold_bits=std::bit_cast<std::uint32_t>(seconds);
    }
    float CompletionThreshold() const {
        return std::bit_cast<float>(stream_.remaining_threshold_bits);
    }
    void SetVolume(float value) {
        if (!std::isfinite(value) || value < 0.0f || value > 1.0f)
            throw std::invalid_argument("Miles music volume");
        volume_ = value;
        (void)AudioStream::SetVolume(stream_, std::bit_cast<std::uint32_t>(value), *this);
    }
    std::array<float, 2> VolumeLevels() const {
        if (silent_active_) return {volume_, volume_};
        if (!stream_.stream) throw std::logic_error("music volume query requires an open stream");
        std::array<float, 2> value{};
        reinterpret_cast<ReadVolume>(read_volume_)(Pointer<void>(stream_.stream), &value[0], &value[1]);
        return value;
    }
    const std::string& LastError() const { return last_error_; }

private:
    void InitializePath(AudioStreamState& state) override { state.path = {}; }
    std::uint32_t CleanupPath(AudioStreamState& state) override {
        path_.clear();
        state.path = {};
        return 0u;
    }
    void CloseMilesStream(std::uint32_t stream) override {
        reinterpret_cast<StreamCommand>(close_stream_)(Pointer<void>(stream));
    }
    std::uint32_t InvokeCallback(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("music stream has no completion callback");
    }
    std::uint32_t CloseTempFile(std::uint32_t file) override {
        return CloseHandle(Pointer<void>(file)) ? 1u : 0u;
    }
    std::uint32_t PauseMilesStream(std::uint32_t stream,
                                    bool paused) override {
        reinterpret_cast<PauseStream>(pause_stream_)(
            Pointer<void>(stream), paused ? 1 : 0);
        return 1u;
    }
    std::uint32_t StreamStatus(std::uint32_t stream) override {
        return reinterpret_cast<MilesStreamStatus>(stream_status_)(
            Pointer<void>(stream));
    }
    void StreamMilliseconds(std::uint32_t stream, std::uint32_t& total,
                            std::uint32_t& current) override {
        int total_ms = 0;
        int current_ms = 0;
        reinterpret_cast<MilesStreamMilliseconds>(stream_ms_)(
            Pointer<void>(stream), &total_ms, &current_ms);
        total = static_cast<std::uint32_t>(total_ms);
        current = static_cast<std::uint32_t>(current_ms);
    }
    std::uint32_t SetStreamVolume(std::uint32_t stream,
                                  std::uint32_t left_bits,
                                  std::uint32_t right_bits) override {
        SetMilesVolume(stream, left_bits, right_bits);
        return 1u;
    }
    void ReadStreamVolume(std::uint32_t stream, std::uint32_t& left_bits,
                          std::uint32_t& right_bits) override {
        float left = 0.0f;
        float right = 0.0f;
        reinterpret_cast<ReadVolume>(read_volume_)(
            Pointer<void>(stream), &left, &right);
        left_bits = std::bit_cast<std::uint32_t>(left);
        right_bits = std::bit_cast<std::uint32_t>(right);
    }
    bool PackageMode() override { return true; }
    bool PackageAlreadyOpen() override { return package_open_; }
    void ClosePackage() override {
        (void)archive_.Close();
        member_.reset();
        package_open_ = false;
    }
    void SetPackagePointer(std::uint32_t) override {}
    bool OpenPackage(std::string_view path) override {
        auto track = std::filesystem::path(path).filename();
        track.replace_extension(".mp3");
        try {
            member_ = music_.ReadPacked(root_ / "gamedata", track.string());
        } catch (const std::exception& error) {
            last_error_ = std::string("Music.cpk: ") + error.what();
            return false;
        }
        if (member_) {
            package_open_ = true;
            return true;
        }
        const auto full = (root_ / std::filesystem::path(path)).string();
        package_open_ = archive_.Open(full.c_str());
        return package_open_;
    }
    std::string ResolveMusicPath(std::string_view path,
                                 std::uint32_t) override {
        return std::string(path.substr(path.find_last_of("/\\") + 1u));
    }
    std::uint32_t OpenPackageFile(std::string_view path) override {
        const std::string member(path);
        if (!member_) member_ = archive_.ReadLoadedMember(member.c_str());
        return member_ && !member_->empty() ? 1u : 0u;
    }
    std::uint32_t AllocatePackedBuffer(std::uint32_t) override {
        return Address(new PackedBuffer);
    }
    std::uint32_t InitializePackedBuffer(std::uint32_t address) override {
        return address;
    }
    AudioPackedFile LoadPackageFile(std::uint32_t,
                                    std::uint32_t buffer) override {
        auto& bytes = Pointer<PackedBuffer>(buffer)->bytes;
        bytes = std::move(*member_);
        packed_bytes_ = bytes.size();
        return {Address(bytes.data()), static_cast<std::uint32_t>(bytes.size())};
    }
    void ClosePackageFile(std::uint32_t) override { member_.reset(); }
    void CleanupPackedBuffer(std::uint32_t) override {}
    void FreePackedBuffer(std::uint32_t buffer) override {
        delete Pointer<PackedBuffer>(buffer);
    }
    std::string TempDirectory(std::uint32_t) override {
        char path[MAX_PATH + 1]{};
        const auto length = GetTempPathA(MAX_PATH, path);
        ULARGE_INTEGER available{};
        constexpr unsigned long long reserve = 8ull * 1024ull * 1024ull;
        if (length > 0u && length < MAX_PATH &&
            GetDiskFreeSpaceExA(path, &available, nullptr, nullptr) &&
            available.QuadPart >= packed_bytes_ + reserve)
            return std::string(path, length);
        auto fallback = root_.string();
        if (!fallback.empty() && fallback.back() != '\\' &&
            fallback.back() != '/')
            fallback += '\\';
        return fallback;
    }
    std::uint32_t TimeMilliseconds() override { return timeGetTime(); }
    std::uint32_t Crc32(std::string_view text) override {
        std::string lower(text);
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        return crc_.Compute(reinterpret_cast<const std::uint8_t*>(
            lower.c_str()));
    }
    std::uint32_t CreateTempFile(std::string_view path) override {
        const std::string name(path);
        HANDLE file = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  0, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_HIDDEN |
                                      FILE_ATTRIBUTE_TEMPORARY |
                                      FILE_FLAG_DELETE_ON_CLOSE,
                                  nullptr);
        return file == INVALID_HANDLE_VALUE ? 0u : Address(file);
    }
    std::uint32_t WriteTempFile(std::uint32_t file, std::uint32_t data,
                                std::uint32_t bytes) override {
        DWORD written{};
        return WriteFile(Pointer<void>(file), Pointer<void>(data), bytes,
                         &written, nullptr) ? written : 0u;
    }
    void RewindTempFile(std::uint32_t file) override {
        (void)SetFilePointer(Pointer<void>(file), 0, nullptr, FILE_BEGIN);
    }
    void RemovePath(std::string_view path) override {
        const std::string name(path);
        (void)DeleteFileA(name.c_str());
    }
    std::uint32_t OpenMilesStream(std::uint32_t driver,
                                  std::string_view path) override {
        const std::string name(path);
        return Address(reinterpret_cast<OpenStream>(open_stream_)(
            Pointer<void>(driver), name.c_str(), 0));
    }
    void StartMilesStream(std::uint32_t stream) override {
        reinterpret_cast<StreamCommand>(start_stream_)(Pointer<void>(stream));
    }
    float MasterVolume() override { return volume_; }
    void SetMilesVolume(std::uint32_t stream, std::uint32_t left,
                        std::uint32_t right) override {
        reinterpret_cast<SetStreamLevelsFn>(set_volume_)(
            Pointer<void>(stream), std::bit_cast<float>(left),
            std::bit_cast<float>(right));
    }
    void SetMilesLoop(std::uint32_t stream, std::uint32_t count) override {
        reinterpret_cast<SetLoopCount>(set_loop_)(Pointer<void>(stream),
                                                  static_cast<int>(count));
    }
    std::uint64_t PerformanceCounter() override {
        LARGE_INTEGER value{};
        QueryPerformanceCounter(&value);
        return static_cast<std::uint64_t>(value.QuadPart);
    }
    void AssignPath(AudioStreamState& state,
                    std::string_view path) override {
        path_ = path;
        state.path.data = Address(path_.data());
        state.path.length = static_cast<std::uint32_t>(path_.size());
        state.path.capacity = state.path.length;
    }

    std::filesystem::path root_;
    NativeMilesDigitalDriver& driver_;
    float volume_ = 1.0f;
    void* open_stream_;
    void* start_stream_;
    void* close_stream_;
    void* pause_stream_;
    void* set_volume_;
    void* read_volume_;
    void* stream_status_;
    void* stream_ms_;
    void* set_loop_;
    PackageNameCrc crc_;
    NativePackageArchive archive_;
    portable::MusicLibrary music_;
    AudioStreamState stream_{};
    std::optional<std::vector<std::uint8_t>> member_;
    std::optional<float> silent_stop_after_;
    std::size_t packed_bytes_ = 0u;
    std::string path_;
    std::string last_error_;
    bool package_open_{};
    bool silent_active_{};
};

NativeMilesMusicStream::NativeMilesMusicStream(
    std::filesystem::path game_root, NativeMilesDigitalDriver& driver)
    : impl_(std::make_unique<Impl>(std::move(game_root), driver)) {}

NativeMilesMusicStream::~NativeMilesMusicStream() = default;

bool NativeMilesMusicStream::Open(std::string_view track,
                                  unsigned loop_count) {
    return impl_->Open(track, loop_count);
}
bool NativeMilesMusicStream::Pause() { return impl_->Pause(); }
bool NativeMilesMusicStream::Resume() { return impl_->Resume(); }
bool NativeMilesMusicStream::FadeIn(float seconds) {
    return impl_->FadeIn(seconds);
}
bool NativeMilesMusicStream::FadeOut(float seconds) {
    return impl_->FadeOut(seconds);
}
void NativeMilesMusicStream::Update(float seconds) {
    impl_->Update(seconds);
}
void NativeMilesMusicStream::Stop() { impl_->Stop(); }
void NativeMilesMusicStream::SetCompletionThreshold(float seconds) {impl_->SetCompletionThreshold(seconds);}
float NativeMilesMusicStream::CompletionThreshold() const {return impl_->CompletionThreshold();}
void NativeMilesMusicStream::SetVolume(float value) { impl_->SetVolume(value); }
std::array<float, 2> NativeMilesMusicStream::VolumeLevels() const { return impl_->VolumeLevels(); }
bool NativeMilesMusicStream::Active() const { return impl_->Active(); }
const std::string& NativeMilesMusicStream::LastError() const {
    return impl_->LastError();
}

}  // namespace pal4
