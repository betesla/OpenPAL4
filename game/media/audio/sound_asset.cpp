#include "media/audio/sound_asset.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <algorithm>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool valid,const char* message){if(!valid)throw std::runtime_error(message);}
std::uint32_t Word(std::span<const std::uint8_t> bytes,std::size_t offset,unsigned count=4) {
    Require(offset<=bytes.size() && count<=bytes.size()-offset,"truncated WAV");std::uint32_t value{};
    for(unsigned i=0;i<count;++i)value|=std::uint32_t(bytes[offset+i])<<(i*8);
    return value;
}
bool Tag(std::span<const std::uint8_t> bytes,std::size_t offset,std::string_view tag) {
    return offset<=bytes.size() && tag.size()<=bytes.size()-offset && std::equal(tag.begin(),tag.end(),bytes.begin()+offset);
}
std::string_view SoundMember(std::string_view path) {
    Require(HasOriginalSoundPrefix(path),"invalid original sound path");
    const auto member=path.substr(kOriginalSoundPrefix.size());
    Require(!member.empty() && member.find_first_of("/\\:") == std::string_view::npos && member.find("..") == std::string_view::npos,"invalid original sound member");
    return member;
}
std::optional<std::vector<std::uint8_t>> ReadLooseSound(
    const std::filesystem::path& root,std::string_view member) {
    const auto file=ResolveOriginalPath(root/std::string(member));
    if(!std::filesystem::exists(file))return {};
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    Require(bool(input),"cannot open original sound");
    const auto size=input.tellg();
    Require(size>0 && size<=64*1024*1024,"invalid original sound length");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    input.seekg(0);
    Require(bool(input.read(reinterpret_cast<char*>(bytes.data()),size)),"truncated original sound file");
    return bytes;
}
std::filesystem::path SoundPatchRoot(const std::filesystem::path& game_data) {
    return game_data.parent_path()/"gamepatch"/"gamedata"/"PALSound";
}
std::vector<std::uint8_t> MissingSound(std::string_view path,std::string_view member) {
    if(path.ends_with(".mp3"))return {};
    throw OriginalSoundNotFound("cannot find original sound: "+std::string(member));
}
struct SoundArchive {
    explicit SoundArchive(const std::filesystem::path& path)
        : stream(path,std::ios::binary), package(stream) {}

    std::optional<std::vector<std::uint8_t>> Read(std::string_view member) {
        std::scoped_lock lock(mutex);
        return package.ReadIfPresent(member);
    }

    std::ifstream stream;
    PackageReader package;
    std::mutex mutex;
};
}
std::vector<std::uint8_t> ReadOriginalSound(const std::filesystem::path& game_data,std::string_view path){
    const auto member=SoundMember(path);
    if(auto file=gameResources.open(member))return file.bytes(64u<<20);
    if(auto bytes=ReadLooseSound(SoundPatchRoot(game_data),member))return std::move(*bytes);
    if(auto bytes=ReadLooseSound(game_data/"PALSound",member))return std::move(*bytes);
    return MissingSound(path,member);
}
SoundReader OpenOriginalSoundArchive(const std::filesystem::path& game_data,bool include_patch) {
    const auto file=ResolveOriginalPath(game_data/"PALSound.cpk");
    if(!std::filesystem::exists(file))return {};
    auto archive=std::make_shared<SoundArchive>(file);
    const auto patch=include_patch ? ResolveOriginalPath(SoundPatchRoot(game_data)) : std::filesystem::path{};
    return [archive=std::move(archive),patch,
            has_patch=include_patch && std::filesystem::is_directory(patch),
            base=game_data/"PALSound"](std::string_view path) {
        const auto member=SoundMember(path);
        const ResourceRegistry::ReadScope epoch(gameResources);
        if(auto file=gameResources.open(member))return file.bytes(64u<<20);
        if(has_patch) {
            if(auto bytes=ReadLooseSound(patch,member))return std::move(*bytes);
        }
        if(auto bytes=archive->Read(member))return std::move(*bytes);
        if(auto bytes=ReadLooseSound(base,member))return std::move(*bytes);
        return MissingSound(path,member);
    };
}
WaveInfo InspectWave(std::span<const std::uint8_t> bytes) {
    Require(bytes.size()>=12 && bytes.size()<=64u*1024*1024 && Tag(bytes,0,"RIFF") && Tag(bytes,8,"WAVE"),"unsupported WAV container");
    Require(Word(bytes,4)==bytes.size()-8,"incorrect WAV RIFF length");WaveInfo result;bool format{},data{};
    for(std::size_t offset=12;offset<bytes.size();) {
        const auto size=Word(bytes,offset+4);Require(size<=bytes.size()-offset-8,"truncated WAV chunk");const auto payload=offset+8;
        if(Tag(bytes,offset,"fmt ")) {
            Require(!format && size>=16,"invalid WAV format chunk");format=true;
            result.codec=Word(bytes,payload,2);result.channels=Word(bytes,payload+2,2);result.sample_rate=Word(bytes,payload+4);result.bits=Word(bytes,payload+14,2);
            Require(result.channels>0 && result.channels<=8 && result.sample_rate>0 && result.sample_rate<=384000 && result.codec>0,"invalid WAV format");
            if(result.codec==1){const auto align=Word(bytes,payload+12,2);Require(result.bits>0 && result.bits%8==0 && align==result.channels*(result.bits/8) && Word(bytes,payload+8)==result.sample_rate*align,"invalid PCM WAV alignment");}
        } else if(Tag(bytes,offset,"data")){Require(!data && size>0,"invalid WAV data chunk");data=true;result.data_bytes=size;}
        offset=payload+size; if(size&1u){Require(offset<bytes.size(),"missing WAV chunk padding");++offset;}
    }
    Require(format && data,"missing WAV format/data");
    if(result.codec==1)Require(result.data_bytes%(result.channels*(result.bits/8))==0,"partial PCM WAV frame");
    return result;
}
}
