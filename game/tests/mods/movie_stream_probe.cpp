// Standalone read-only smoke. Link pal4_mod_core, package reader and the
// FFmpeg decoder TU. On Android define PAL4_ANDROID_MODS, link mediandk and dl.
#include "core/mods/streams.h"
#include "core/resources/mounted_resource.h"
#include "media/video/ffmpeg/bink_decoder.h"
#include <chrono>
#include <iostream>
#include <thread>

namespace {
using namespace pal4::mods;
struct Source final:pal4::portable::ResourceMount{
    Streams files;
    explicit Source(const char* store):files(store){}
    bool lookup(const char* path,std::uint64_t& size)const override{
        if(!files.contains(path))return false;
        size=files.size(path);return true;
    }
    void read(const char* path,std::uint64_t offset,std::span<std::uint8_t> out)const override{
        if(files.read(path,offset,{reinterpret_cast<char*>(out.data()),out.size()})!=out.size())
            throw std::runtime_error("short read");
    }
};
}
int main(int argc,char** argv)try{
    if(argc!=6)throw std::invalid_argument("movie.p4mod trust.json store originalVideo.cpk 1a.bik");
    const auto package=read_package(argv[1],read_json(argv[2]));
    if(package.verified_signer.empty())throw std::runtime_error("expected a signed package");
    const auto key=std::string("media/movie/")+argv[5];
    const auto route=package.manifest.at("resources").at(key).get<std::string>();
    const auto movie=parse_json(package.files.at(route),route).at("sources").at(0).at("member").get<std::string>();
    auto src=std::make_shared<Source>(argv[3]);
    src->files.mount("stream/"+movie,package);
    src->files.verify(false);
    auto& registry=pal4::portable::gameResources;
    registry.publish(src);
    pal4::ffmpeg::BinkDecoder decoder(argv[4],movie);
    registry.withdraw(src.get());src.reset();
    // Decoder, not the mutable registry, must keep the selected bytes alive.
    unsigned pictures{},audio{};
    using clock=std::chrono::steady_clock;
    auto until=clock::now()+std::chrono::seconds(10);
    for(int i=0;i<500&&clock::now()<until&&(pictures<2||audio<2);++i){
        using Frame=pal4::ffmpeg::MovieFrame;
        Frame frame{};
        if(!decoder.Next(frame))break;
        if(frame.kind==Frame::Kind::pending){std::this_thread::sleep_for(std::chrono::milliseconds(12));continue;}
        if(frame.kind==Frame::Kind::video){
            if(frame.width<=0||frame.height<=0||frame.bytes.size()!=size_t(frame.width)*frame.height*4)
                throw std::runtime_error("invalid picture");
            if(!pictures)std::cout<<"first frame "<<frame.width<<"x"<<frame.height<<" at "<<frame.time<<"\n";
            ++pictures;
        }else if(frame.sample_rate>0&&!frame.bytes.empty())++audio;
        if(pictures>6||audio>64)break;
    }
    if(pictures<2||audio<2)throw std::runtime_error("no short A/V pair");
    std::cout<<"PASS pinned "<<movie<<" decoder="<<decoder.Backend()<<" video="<<pictures<<" audio="<<audio<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
