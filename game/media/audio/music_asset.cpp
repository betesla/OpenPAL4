#include "music_asset.h"
#include "core/resources/read_reserve.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <fstream>
#include <list>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
namespace fs = std::filesystem;
std::string SmpName(std::string_view member) {
    if(member.size()<=4 || member.size()>=324 || member.find_first_of("/\\:")!=member.npos ||
       member.find('\0')!=member.npos || member.find("..")!=member.npos)
        throw std::invalid_argument("invalid original music member");
    const auto extension=member.substr(member.size()-4);
    if(extension[0]!='.' || (extension[1]!='m' && extension[1]!='M') ||
       (extension[2]!='p' && extension[2]!='P') || extension[3]!='3')
        throw std::invalid_argument("expected an MP3 music member");
    return std::string(member.substr(0,member.size()-4))+".smp";
}
struct Source {
    fs::path path;
    fs::file_time_type modified{};
    std::uintmax_t size{};
    bool cacheable{};
    explicit Source(const fs::path& file):path(file) {
        std::error_code ec;
        modified=fs::last_write_time(path,ec);
        if(!ec)size=fs::file_size(path,ec);
        cacheable=!ec;
    }
    bool operator==(const Source&) const=default;
};
struct Archive {
    Source source;
    std::ifstream stream;
    PackageReader index;
    explicit Archive(const Source& file):source(file),stream(file.path,std::ios::binary),index(stream) {}
};
}
struct MusicLibrary::Impl {
    std::unique_ptr<Archive> outer;
    struct Track {
        Source source;
        std::string member;
        std::vector<std::uint8_t> bytes;
    };
    std::list<Track> tracks;

    template<class Load>
    std::vector<std::uint8_t> Cached(const Source& source,std::string_view member,Load load) {
        if(!source.cacheable)return load();
        for(auto it=tracks.begin();it!=tracks.end();++it){
            if(it->source.path!=source.path || it->member!=member)continue;
            if(it->source!=source){
                tracks.erase(it);
                break;
            }
            tracks.splice(tracks.begin(),tracks,it);
            try{return tracks.front().bytes;}
            catch(const std::bad_alloc&){
                if(!reserve::Bank::current)throw;
                auto bytes=std::move(tracks.front().bytes);
                tracks.clear();
                return bytes;
            }
        }
        const auto* bank=reserve::Bank::current;
        const auto donations=bank?bank->donated:0;
        auto bytes=load();
        // Keep a last-resort allocation in the caller rather than duplicating it.
        if(bank && bank->donated!=donations){tracks.clear();return bytes;}
        // Field -> battle -> victory -> field. Keep the original SDL cache limits.
        constexpr std::size_t budget=12u*1024*1024;
        if(bytes.size()<=budget){
            auto used=bytes.size();
            for(const auto& track:tracks)used+=track.bytes.size();
            while(tracks.size()>=3 || used>budget){
                used-=tracks.back().bytes.size();
                tracks.pop_back();
            }
            try{tracks.push_front({source,std::string(member),bytes});}
            catch(const std::bad_alloc&){
                if(!bank)throw;
                tracks.clear();
            }
        }
        return bytes;
    }
};
MusicLibrary::MusicLibrary():impl_(std::make_unique<Impl>()) {}
MusicLibrary::~MusicLibrary()=default;

std::optional<std::vector<std::uint8_t>> MusicLibrary::ReadPacked(
    const fs::path& game_data,std::string_view member) {
    const auto smp=SmpName(member);
    const auto file=ResolveOriginalPath(game_data/"Music.cpk");
    auto& archive=impl_->outer;
    if(!fs::exists(file)){
        archive.reset();
        return std::nullopt;
    }
    const Source source(file);
    if(!archive || !source.cacheable || source!=archive->source)
        archive=std::make_unique<Archive>(source);
    if(!archive->index.Find(smp))return std::nullopt;
    return impl_->Cached(source,member,[&]{
        PackageReader package(archive->index,smp);
        return package.Read(member);
    });
}

std::vector<std::uint8_t> MusicLibrary::Read(const fs::path& game_data,std::string_view member) {
    if(auto bytes=ReadPacked(game_data,member))return std::move(*bytes);
    const Source source(ResolveOriginalPath(game_data/"Music"/SmpName(member)));
    return impl_->Cached(source,member,[&]{
        std::ifstream input(source.path,std::ios::binary);
        if(!input)throw std::runtime_error("original music package missing: "+std::string(member));
        PackageReader package(input);
        return package.Read(member);
    });
}
}
