#pragma once
#include "core/extensions/presentation/bmp_encode.h"
#include "core/extensions/presentation/still_jpeg.h"
#include "core/mods/frame_controls.h"
#include "third_party/lodepng/lodepng.h"
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <ostream>
#include <system_error>

namespace pal4::presentation::still {
using mods::controls::Codec;
using mods::controls::Shot;
namespace fs=std::filesystem;
struct Image {
    int width,height;
    std::span<const std::uint8_t> rgba; // top-down opaque RGBA
    void validate() const {
        if(width<1 || height<1 || width>16384 || height>16384 ||
           rgba.size()!=std::size_t(width)*height*4 || rgba.size()>256u*1024*1024)
            throw std::invalid_argument("invalid presentation frame size");
    }
};
inline std::vector<std::uint8_t> Encode(Image frame,Shot shot){
    frame.validate();
    if(shot.codec==Codec::Bmp)return Bmp(frame);
    if(shot.codec==Codec::Jpeg)return jpeg::encode(frame.width,frame.height,frame.rgba,shot.quality);
    std::vector<std::uint8_t> bytes;
    if(lodepng::encode(bytes,frame.rgba.data(),frame.width,frame.height,LCT_RGBA,8))
        throw std::runtime_error("PNG encoding failed");
    return bytes;
}

// Use a host-selected root and generated components only, never mod paths.
// Exclusive creation handles simultaneous clients as well as repeated shots.
inline fs::path Write(const fs::path& root,std::time_t now,Codec codec,std::span<const std::uint8_t> bytes){
    if(root.empty() || bytes.empty())throw std::invalid_argument("missing capture root or frame");
    const auto folder=root/"snapshoot";
    fs::create_directories(folder);
    if(!fs::is_directory(fs::symlink_status(folder)))throw std::runtime_error("unsafe screenshot directory");
    std::tm local{};
#ifdef _WIN32
    if(localtime_s(&local,&now))throw std::runtime_error("local time unavailable");
#else
    if(!localtime_r(&now,&local))throw std::runtime_error("local time unavailable");
#endif
    char stamp[64]{};
    if(!std::strftime(stamp,sizeof(stamp),"%Y-%m-%d-%H-%M-%S",&local))
        throw std::runtime_error("timestamp unavailable");
    const auto extension=codec==Codec::Png?".png":codec==Codec::Jpeg?".jpg":".bmp";
    for(int i=0;i<=999;++i){
        char suffix[16]{};
        if(i)std::snprintf(suffix,sizeof(suffix),"-%03d",i);
        const auto file=folder/(std::string(stamp)+suffix+extension);
#ifdef _WIN32
        auto* stream=_wfopen(file.c_str(),L"wbx");
#else
        auto* stream=std::fopen(file.c_str(),"wbx");
#endif
        if(!stream){
            if(errno==EEXIST)continue;
            throw std::system_error(errno,std::generic_category(),"create screenshot");
        }
        const auto n=std::fwrite(bytes.data(),1,bytes.size(),stream);
        const auto closed=std::fclose(stream);
        if(n==bytes.size() && !closed)return file;
        std::error_code ec;
        fs::remove(file,ec);
        throw std::runtime_error("writing screenshot failed");
    }
    throw std::runtime_error("screenshot sequence exhausted");
}
inline fs::path Save(const fs::path& root,Image image,Shot shot,std::time_t now,std::ostream& log){
    image.validate();
    try{
        return Write(root,now,shot.codec,Encode(image,shot));
    }catch(const std::exception& e){
        if(shot.codec==Codec::Bmp)throw;
        log<<"presentation capture fallback BMP: "<<e.what()<<std::endl;
        return Write(root,now,Codec::Bmp,Encode(image,{Codec::Bmp,95}));
    }
}
} // namespace pal4::presentation::still
