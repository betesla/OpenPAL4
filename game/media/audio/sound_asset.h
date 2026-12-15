#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable {
class OriginalSoundNotFound : public std::runtime_error {
public: using std::runtime_error::runtime_error;
};
inline constexpr std::string_view kOriginalSoundPrefix="gamedata\\PALSound\\";
inline bool HasOriginalSoundPrefix(std::string_view path) noexcept {
    if(path.size()<kOriginalSoundPrefix.size())return false;
    for(std::size_t i=0;i<kOriginalSoundPrefix.size();++i){
        auto fold=[](char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;};
        if(fold(path[i])!=fold(kOriginalSoundPrefix[i]))return false;
    }
    return true;
}
inline bool HasWaveExtension(std::string_view path) noexcept {
    if(path.size()<4)return false;
    const auto extension=path.substr(path.size()-4);
    return extension[0]=='.' && (extension[1]=='w' || extension[1]=='W') &&
        (extension[2]=='a' || extension[2]=='A') && (extension[3]=='v' || extension[3]=='V');
}
struct WaveInfo {std::uint32_t codec{},channels{},sample_rate{},bits{},data_bytes{};};
WaveInfo InspectWave(std::span<const std::uint8_t> bytes);
std::vector<std::uint8_t> ReadOriginalSound(const std::filesystem::path& game_data,std::string_view original_path);
using SoundReader=std::function<std::vector<std::uint8_t>(std::string_view)>;
// Returns an empty reader when the optional sound archive is absent.
SoundReader OpenOriginalSoundArchive(const std::filesystem::path& game_data,bool include_patch=true);
}
