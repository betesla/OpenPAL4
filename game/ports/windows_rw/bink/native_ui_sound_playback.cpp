#include "ui/game/native_ui_sound_playback.h"
#include "ports/windows_rw/bink/native_miles_sound_2d_runtime.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace pal4 {
namespace {
std::uint32_t Address(const void* pointer) {
    static_assert(sizeof(void*) == sizeof(std::uint32_t));
    return reinterpret_cast<std::uint32_t>(pointer);
}
constexpr std::string_view kPrefix="gamedata\\palSound\\";
void Require(bool value) {
    if (!value) throw std::invalid_argument("native UI sound playback contract");
}
}
void NativeUiSoundPlayback::Play(std::string_view file, std::uint8_t flag) {
    try { (void)AudioPlaybackHandle::PlayMusic(file, flag, *this); }
    catch (...) { path_.clear(); throw; }
}
void NativeUiSoundPlayback::WriteWord(std::uint32_t address, std::uint32_t value) {
    Require(address==AudioPlaybackHandle::kAddress); handle_=value;
}
std::uint8_t NativeUiSoundPlayback::IsPlaying(std::uint32_t address) {
    Require(address==AudioPlaybackHandle::kAddress); return sounds_.IsPlaying(handle_);
}
void NativeUiSoundPlayback::InitializePath(AudioPathState& path, std::uint8_t,
                                          std::string_view prefix) {
    Require(prefix==kPrefix);
    path_.assign(prefix.size()+2u, '\0');
    std::copy(prefix.begin(),prefix.end(),path_.begin()+1u);
    path={Address(path_.data()+1u),static_cast<std::uint32_t>(prefix.size()),
          static_cast<std::uint32_t>(prefix.size())};
}
bool NativeUiSoundPlayback::AllocateText(AudioPathState& path, std::uint32_t length,
                                        std::uint8_t mode) {
    Require(mode==0u && !path_.empty() && path.data==Address(path_.data()+1u));
    path_.resize(static_cast<std::size_t>(length)+2u);
    path.data=Address(path_.data()+1u); path.capacity=length; return true;
}
char* NativeUiSoundPlayback::Resolve(std::uint32_t address, std::size_t size) {
    const auto begin=Address(path_.data());
    Require(!path_.empty() && address>=begin && address-begin<=path_.size() &&
            size<=path_.size()-(address-begin));
    return path_.data()+(address-begin);
}
void NativeUiSoundPlayback::CopyText(std::uint32_t destination, std::string_view text) {
    std::copy(text.begin(),text.end(),Resolve(destination,text.size()));
}
void NativeUiSoundPlayback::WriteByte(std::uint32_t address, std::uint8_t value) {
    *Resolve(address,1u)=static_cast<char>(value);
}
std::uint8_t NativeUiSoundPlayback::ReadByte(std::uint32_t address) {
    return static_cast<std::uint8_t>(*Resolve(address,1u));
}
std::uint32_t NativeUiSoundPlayback::EmptyString() { return Address(&empty_); }
std::uint32_t NativeUiSoundPlayback::Play(std::uint8_t, std::uint32_t path,
                                        std::uint32_t repeat) {
    Require(repeat==1u && !path_.empty() && path==Address(path_.data()+1u));
    const std::string_view name(path_.data()+1u,path_.size()-2u);
    Require(name.starts_with(kPrefix));
    const auto sound=sounds_.PlayNamedSound(name.substr(kPrefix.size()),1);
    // IDA658EAB/65902D returns handle0 for a closed backend or failed sample.
    // AudioPlaybackHandle publishes that result and releases the path normally.
    return sound;
}
std::uint8_t NativeUiSoundPlayback::Free(std::uint32_t address) {
    Require(!path_.empty() && address==Address(path_.data())); path_.clear(); return 0u;
}
}  // namespace pal4
