#include "ports/windows_rw/bink/native_miles_sound_2d_runtime.h"

#include "ports/windows_rw/bink/native_miles_digital_driver.h"
#include "media/audio/sound_asset.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <bit>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>
#include <cmath>

static_assert(sizeof(void*) == sizeof(std::uint32_t));

namespace pal4 {
namespace {

void* Export(void* library, const char* name) {
    auto* address = GetProcAddress(static_cast<HMODULE>(library), name);
    if (!address)
        throw std::runtime_error(std::string("Missing Miles export: ") + name);
    return reinterpret_cast<void*>(address);
}

using AllocateSample = void* (__stdcall*)(void*);
using ReleaseSample = void (__stdcall*)(void*);
using SampleCommand = void (__stdcall*)(void*);
using SetSampleFile = int (__stdcall*)(void*, const void*, int);
using SetSampleVolume = void (__stdcall*)(void*, float, float);
using SetSampleLoop = void (__stdcall*)(void*, int);
using SampleStatus = int (__stdcall*)(void*);

bool ValidSoundName(std::string_view name) {
    return !name.empty() &&
        std::all_of(name.begin(), name.end(), [](unsigned char c) {
            return std::isalnum(c) || c == '_' || c == '-';
        });
}

}  // namespace

struct NativeMilesSound2dRuntime::Sample {
    void* handle{};
    void* end{};
    void* release{};
    std::vector<std::uint8_t> bytes;
    bool silent_loop{};

    ~Sample() {
        if (!handle) return;
        reinterpret_cast<SampleCommand>(end)(handle);
        reinterpret_cast<ReleaseSample>(release)(handle);
    }
};

NativeMilesSound2dRuntime::NativeMilesSound2dRuntime(
    std::filesystem::path game_root, NativeMilesDigitalDriver& driver,
    SoundNameResolver sound_name,DriverRequirement requirement)
    : game_root_(std::move(game_root)), driver_(driver),
      sound_name_(std::move(sound_name)),
      allocate_sample_(Export(driver.Library(),
                              "_AIL_allocate_sample_handle@4")),
      release_sample_(Export(driver.Library(),
                             "_AIL_release_sample_handle@4")),
      init_sample_(Export(driver.Library(), "_AIL_init_sample@4")),
      set_sample_file_(Export(driver.Library(), "_AIL_set_sample_file@12")),
      set_sample_volume_(Export(driver.Library(),
                                "_AIL_set_sample_volume_levels@12")),
      set_sample_loop_(Export(driver.Library(),
                              "_AIL_set_sample_loop_count@8")),
      start_sample_(Export(driver.Library(), "_AIL_start_sample@4")),
      sample_status_(Export(driver.Library(), "_AIL_sample_status@4")),
      end_sample_(Export(driver.Library(), "_AIL_end_sample@4")) {
    read_sample_volume_ = Export(driver.Library(), "_AIL_sample_volume_levels@12");
    if (!driver_.Handle() && !driver_.Silent() && requirement==DriverRequirement::Open)
        throw std::invalid_argument("PAL4 Miles 2D sound needs an open driver");
    sound_archive_=portable::OpenOriginalSoundArchive(game_root_/"gamedata");
}

NativeMilesSound2dRuntime::~NativeMilesSound2dRuntime() { StopAll(); }
void NativeMilesSound2dRuntime::SetVolume(float value) {
    if (!std::isfinite(value) || value < 0.0f || value > 1.0f)
        throw std::invalid_argument("Miles sample volume");
    volume_ = value;
    for (auto& [id, sample] : samples_) {
        if (sample->handle)
            reinterpret_cast<SetSampleVolume>(set_sample_volume_)(sample->handle, value, value);
    }
}
std::array<float, 2> NativeMilesSound2dRuntime::VolumeLevels(std::uint32_t id) const {
    const auto found = samples_.find(id);
    if (found == samples_.end()) throw std::invalid_argument("Miles sample volume handle");
    if (!found->second->handle) return {volume_, volume_};
    std::array<float, 2> value{};
    using Read = void (__stdcall*)(void*, float*, float*);
    reinterpret_cast<Read>(read_sample_volume_)(found->second->handle, &value[0], &value[1]);
    return value;
}

std::string_view NativeMilesSound2dRuntime::SoundName(
    std::uint32_t source) {
    if (!sound_name_) throw std::logic_error("PAL4 sound script-name resolver is not bound");
    return sound_name_(source);
}

std::uint32_t NativeMilesSound2dRuntime::AudioManager() {
    return reinterpret_cast<std::uint32_t>(driver_.Handle());
}

std::uint32_t NativeMilesSound2dRuntime::PlaySound(
    std::uint32_t audio, std::uint32_t source, std::string_view path,
    std::int32_t mode) {
    last_error_.clear();
    const auto name = SoundName(source);
    const auto expected = std::string("gamedata\\PALSound\\") +
        std::string(name) + ".wav";
    if (audio != AudioManager() || !ValidSoundName(name) || path != expected ||
        mode < 0) {
        last_error_ = "invalid PAL4 2D sound request";
        return 0u;
    }
    return PlayNamedSound(std::string(name) + ".wav", mode);
}

std::uint32_t NativeMilesSound2dRuntime::PlayNamedSound(
    std::string_view filename, std::int32_t mode) {
    last_error_.clear();
    if(!driver_.Handle() && !driver_.Silent()) {
        last_error_="PAL4 Miles digital driver is not initialized";
        return 0u;
    }
    // IDA65A380 handles PCM WAV and decompresses MP3 with Miles ASI before
    // passing the resulting WAV buffer to the ordinary sample API.
    const auto extension=filename.size()>=4u?filename.substr(filename.size()-4u):std::string_view{};
    const auto matches=[&](std::string_view expected){return extension.size()==expected.size() &&
        std::equal(extension.begin(),extension.end(),expected.begin(),
            [](unsigned char a,unsigned char b){return std::tolower(a)==std::tolower(b);});};
    const bool mp3=matches(".mp3");
    if ((!matches(".wav") && !mp3) || mode < 0) {
        last_error_ = "invalid PAL4 UI sound filename/mode";
        return 0u;
    }
    const auto name = filename.substr(0u, filename.size() - 4u);
    if (!ValidSoundName(name)) {
        last_error_ = "invalid PAL4 UI sound name";
        return 0u;
    }
    if (driver_.Silent()) {
        auto sample = std::make_unique<Sample>();
        sample->silent_loop = mode == 0;
        const auto id = next_id_++;
        samples_.emplace(id, std::move(sample));
        return id;
    }
    const auto basename=std::string(name)+(mp3?".mp3":".wav");
    auto file = game_root_ / "gamepatch" / "gamedata" / "PALSound" / basename;
    if(!std::filesystem::is_regular_file(file))file=game_root_ / "gamedata" / "PALSound" / basename;
    auto sample = std::make_unique<Sample>();
    if(sound_archive_) {
        try {sample->bytes=sound_archive_("gamedata\\PALSound\\"+basename);}
        catch(const portable::OriginalSoundNotFound&) {sample->bytes.clear();}
        if(sample->bytes.empty()) {last_error_="PAL4 2D sound file is missing: "+file.string();return 0u;}
    } else {
        std::ifstream stream(file, std::ios::binary);
        if (!stream) {last_error_ = "PAL4 2D sound file is missing: " + file.string();return 0u;}
        sample->bytes.assign(std::istreambuf_iterator<char>(stream), {});
        if (sample->bytes.empty() || stream.bad()) {
            last_error_ = "PAL4 2D sound file cannot be read: " + file.string();return 0u;
        }
    }
    if(mp3){
        using Decompress=int (__stdcall*)(const void*,unsigned,const char*,void**,unsigned*,void*);
        using Free=void (__stdcall*)(void*);
        const auto decompress=reinterpret_cast<Decompress>(Export(driver_.Library(),"_AIL_decompress_ASI@24"));
        const auto release=reinterpret_cast<Free>(Export(driver_.Library(),"_AIL_mem_free_lock@4"));
        void* decoded{};unsigned bytes{};
        const auto ok=decompress(sample->bytes.data(),static_cast<unsigned>(sample->bytes.size()),".mp3",&decoded,&bytes,nullptr);
        const std::unique_ptr<void,Free> owner(decoded,release);
        if(!ok || !decoded || !bytes){last_error_="Miles cannot decode dialogue MP3: "+file.string()+": "+driver_.LastError();return 0u;}
        const auto* begin=static_cast<const std::uint8_t*>(decoded);
        sample->bytes.assign(begin,begin+bytes);
    }
    sample->handle = reinterpret_cast<AllocateSample>(allocate_sample_)(
        driver_.Handle());
    if (!sample->handle) {
        last_error_ = "Miles cannot allocate a 2D sample: " + driver_.LastError();
        return 0u;
    }
    sample->end = end_sample_;
    sample->release = release_sample_;
    reinterpret_cast<SampleCommand>(init_sample_)(sample->handle);
    if (!reinterpret_cast<SetSampleFile>(set_sample_file_)(
            sample->handle, sample->bytes.data(), 0)) {
        last_error_ = "Miles cannot open a 2D sample: " + driver_.LastError();
        return 0u;
    }
    reinterpret_cast<SetSampleVolume>(set_sample_volume_)(
        sample->handle, volume_, volume_);
    reinterpret_cast<SetSampleLoop>(set_sample_loop_)(sample->handle, mode);
    reinterpret_cast<SampleCommand>(start_sample_)(sample->handle);
    const auto id = next_id_++;
    samples_.emplace(id, std::move(sample));
    return id;
}

std::uint32_t NativeMilesSound2dRuntime::Play(std::string_view path,bool spatial,bool once,
    const std::array<float,3>&,float,float) {
    if(spatial) throw std::logic_error("Miles effect spatial provider is not bound");
    constexpr std::string_view prefix="gamedata\\PALSound\\";
    if(!path.starts_with(prefix)) throw std::invalid_argument("effect sound path prefix");
    auto h=PlayNamedSound(path.substr(prefix.size()),once?1:0);
    if(!h) throw std::runtime_error(LastError());return h;
}
bool NativeMilesSound2dRuntime::SetPosition(std::uint32_t,const std::array<float,3>&) {
    // IDA65A2D0 rejects the 2D AudioSample class before calling the spatial API.
    return false;
}

std::uint32_t NativeMilesSound2dRuntime::ScriptExecutor() {
    return reinterpret_cast<std::uint32_t>(this);
}

std::int32_t NativeMilesSound2dRuntime::InsertSoundId(
    std::uint32_t executor, std::uint32_t handle) {
    if (executor != ScriptExecutor() || !samples_.contains(handle)) return -1;
    // IDA6008A0: script IDs start at zero, independently of audio handles.
    // Use host STL for the registry instead of reconstructing VC6 tree internals.
    const auto id = std::bit_cast<std::int32_t>(next_script_id_);
    script_sounds_.try_emplace(id, handle);
    ++next_script_id_;
    return id;
}

void NativeMilesSound2dRuntime::SetCurrentHandle(
    std::uint32_t address, std::uint32_t handle) {
    if (address != ScriptExecutor() + 0x20u)
        throw std::invalid_argument("PAL4 current sound handle address");
    current_handle_ = handle;
}

std::uint32_t NativeMilesSound2dRuntime::Status(std::uint32_t id) const {
    const auto found = samples_.find(id);
    if (found == samples_.end()) return 0u;
    if (!found->second->handle) return found->second->silent_loop ? 4u : 2u;
    return static_cast<std::uint32_t>(
        reinterpret_cast<SampleStatus>(sample_status_)(found->second->handle));
}

std::array<std::uint32_t,2> NativeMilesSound2dRuntime::SampleMilliseconds(std::uint32_t id) const {
    const auto found=samples_.find(id);
    if(found==samples_.end() || !found->second->handle)return {};
    using Position=void (__stdcall*)(void*,int*,int*);
    int total{},current{};
    reinterpret_cast<Position>(Export(driver_.Library(),"_AIL_sample_ms_position@12"))(
        found->second->handle,&total,&current);
    return {static_cast<std::uint32_t>(total),static_cast<std::uint32_t>(current)};
}
std::array<std::uint32_t,3> NativeMilesSound2dRuntime::SampleData(std::uint32_t id) const {
    const auto found=samples_.find(id);
    if(found==samples_.end() || !found->second->handle)return {};
    const auto& sample=*found->second;
    return {reinterpret_cast<std::uint32_t>(sample.handle),
        reinterpret_cast<std::uint32_t>(sample.bytes.data()),static_cast<std::uint32_t>(sample.bytes.size())};
}

std::uint32_t NativeMilesSound2dRuntime::CheckActive(
    std::uint32_t handle_address) {
    return handle_address == ScriptExecutor() + 0x20u &&
        Status(current_handle_) == 4u ? 1u : 0u;
}

bool NativeMilesSound2dRuntime::IsPlaying(std::uint32_t handle) const {
    return Status(handle) == 4u;
}

void NativeMilesSound2dRuntime::Release(std::uint32_t id) noexcept {
    const auto found = samples_.find(id);
    if (found == samples_.end()) return;
    samples_.erase(found);
    if (current_handle_ == id) current_handle_ = 0u;
}

std::uint32_t NativeMilesSound2dRuntime::StopCurrent(
    std::uint32_t handle_address) {
    if (handle_address != ScriptExecutor() + 0x20u) return 0u;
    const auto id = current_handle_;
    Release(id);
    return id != 0u ? 1u : 0u;
}

std::uint32_t NativeMilesSound2dRuntime::RemoveSoundId(
    std::uint32_t executor, std::int32_t id) {
    if (executor != ScriptExecutor()) return 0u;
    const auto found = script_sounds_.find(id);
    if (found == script_sounds_.end()) return 0u;
    Release(found->second);
    script_sounds_.erase(found);
    return 1u;
}

bool NativeMilesSound2dRuntime::StopSample(std::uint32_t handle) noexcept {
    if (!samples_.contains(handle)) return false;
    Release(handle);
    return true;
}

std::vector<std::uint32_t> NativeMilesSound2dRuntime::SampleHandles()const {
    std::vector<std::uint32_t> result;result.reserve(samples_.size());for(const auto& [id,sample]:samples_)result.push_back(id);return result;
}
void NativeMilesSound2dRuntime::Update() {
    std::vector<std::uint32_t> finished;
    for (const auto& [id, sample] : samples_) {
        if (Status(id) != 4u) finished.push_back(id);
    }
    for (const auto id : finished) Release(id);
}

void NativeMilesSound2dRuntime::ResetScriptData() noexcept {
    for (const auto& [id, handle] : script_sounds_) Release(handle);
    script_sounds_.clear();
    next_script_id_ = 0u;
}

void NativeMilesSound2dRuntime::StopAll() noexcept {
    ResetScriptData();
    while (!samples_.empty()) Release(samples_.begin()->first);
}

}  // namespace pal4
