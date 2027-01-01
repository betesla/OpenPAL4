#include "movie_stream.h"
#include "core/resources/package.h"
#include "core/resources/mounted_resource.h"
#include <mpv/stream_cb.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <stdexcept>
namespace pal4::sdl_game {
struct MovieStream::Impl {
    portable::MountedResource pinned;
    std::string path,member;std::shared_ptr<const std::vector<std::uint8_t>> memory;
    struct Reader {
        std::ifstream input;std::unique_ptr<portable::PackageReader> package;std::unique_ptr<portable::PackageMemberStream> stream;
        std::string member;std::shared_ptr<const std::vector<std::uint8_t>> memory;std::uint64_t position{},size{};std::atomic<bool> cancelled{false};
        portable::MountedResource pinned;
        explicit Reader(const Impl& source):member(source.member),memory(source.memory),pinned(source.pinned){
            if(pinned){size=pinned.size;return;}
            if(memory){size=memory->size();return;}
            input.open(source.path,std::ios::binary);
            if(!input){throw std::runtime_error("cannot open movie package stream");}
            package=std::make_unique<portable::PackageReader>(input);
            stream=std::make_unique<portable::PackageMemberStream>(*package,member);size=stream->Size();
        }
    };
    static std::int64_t Read(void* cookie,char* data,std::uint64_t size){
        auto& r=*static_cast<Reader*>(cookie);if(r.cancelled)return -1;
        try{
            const auto requested=static_cast<std::size_t>(std::min({size,std::uint64_t(65536),r.size-r.position}));
            if(r.stream)r.stream->Seek(r.position);
            const auto target=std::span<std::uint8_t>(reinterpret_cast<std::uint8_t*>(data),requested);
            const auto count=r.memory?requested:r.pinned?r.pinned.read(r.position,target):r.stream->Read(target);
            if(r.memory && count)std::memcpy(data,r.memory->data()+r.position,count);
            r.position+=count;return static_cast<std::int64_t>(count);
        }catch(...){return -1;}
    }
    static std::int64_t Seek(void* cookie,std::int64_t position){auto& r=*static_cast<Reader*>(cookie);if(r.cancelled || position<0 || std::uint64_t(position)>r.size)return MPV_ERROR_GENERIC;r.position=std::uint64_t(position);return position;}
    static std::int64_t Size(void* cookie){return static_cast<std::int64_t>(static_cast<Reader*>(cookie)->size);}
    static void Cancel(void* cookie){static_cast<Reader*>(cookie)->cancelled=true;}
    static void Close(void* cookie){delete static_cast<Reader*>(cookie);}
    static int Open(void* source,char* uri,mpv_stream_cb_info* info){
        if(std::strcmp(uri,"pal4cpk://movie")!=0)return MPV_ERROR_LOADING_FAILED;
        try{auto reader=std::make_unique<Reader>(*static_cast<Impl*>(source));*info={};info->cookie=reader.release();info->read_fn=Read;info->seek_fn=Seek;info->size_fn=Size;info->close_fn=Close;info->cancel_fn=Cancel;return 0;}catch(...){return MPV_ERROR_LOADING_FAILED;}
    }
};
MovieStream::MovieStream(std::string package,std::string member):impl_(std::make_unique<Impl>()){
    // mpv may invoke Open on a worker after the selected profile changed.
    // Acquire the entire verified generation on the calling game thread.
    if(member.starts_with("movies/")){
        impl_->pinned=portable::gameResources.open(member);
        if(!impl_->pinned || impl_->pinned.size>std::uint64_t(INT64_MAX))
            throw std::runtime_error("unavailable mounted movie");
    }
    impl_->path=std::move(package);impl_->member=std::move(member);
}
MovieStream::MovieStream(std::vector<std::uint8_t> bytes):impl_(std::make_unique<Impl>()){impl_->memory=std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes));}
MovieStream::~MovieStream()=default;
void MovieStream::Bind(mpv_handle* mpv){const auto result=mpv_stream_cb_add_ro(mpv,"pal4cpk",impl_.get(),Impl::Open);if(result<0)throw std::runtime_error(std::string("movie stream registration: ")+mpv_error_string(result));}
}
