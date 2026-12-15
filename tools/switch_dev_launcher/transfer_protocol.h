#pragma once
#include <charconv>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace pal4::dev {
enum class UploadKind { Nro, Shader, Ui, Data, Mod, Pal4, Vulkan };
struct UploadHeader {
    std::uint64_t bytes{};
    std::string sha256;
    UploadKind kind=UploadKind::Nro;
    std::size_t path_bytes{};
    bool batch{}, done{};
};

inline std::uint64_t UploadNumber(std::string_view text){
    std::uint64_t value{};
    const auto result=std::from_chars(text.data(),text.data()+text.size(),value);
    if(result.ec!=std::errc{} || result.ptr!=text.data()+text.size())
        throw std::runtime_error("invalid upload size");
    return value;
}

inline UploadHeader ParseUpload(const std::string& line,bool usb=false){
    if(usb && line=="PAL4END1"){
        UploadHeader end;
        end.done=true;
        return end;
    }
    std::istringstream in(line);
    std::string verb,bytes,extra;
    UploadHeader header;
    if(!(in>>verb>>bytes>>header.sha256) || header.sha256.size()!=64)
        throw std::runtime_error("invalid upload header");
    header.bytes=UploadNumber(bytes);
    if(verb=="PAL4PUT1"){
        if(usb?header.bytes>0xffffffffull:(header.bytes<128 || header.bytes>512ull*1024*1024))
            throw std::runtime_error("invalid NRO size");
    }else if(usb && (verb=="PAL4RES1" || verb=="PAL4FILE1")){
        std::string kind,path_size;
        if(!(in>>kind>>path_size) || header.bytes>0xffffffffull)
            throw std::runtime_error("invalid resource header");
        header.batch=verb=="PAL4FILE1";
        if(header.batch && kind=="pal4")header.kind=UploadKind::Pal4;
        else if(header.batch && kind=="vulkan")header.kind=UploadKind::Vulkan;
        else if(header.batch)throw std::runtime_error("unknown PAL4 root");
        else if(kind=="shader")header.kind=UploadKind::Shader;
        else if(kind=="ui")header.kind=UploadKind::Ui;
        else if(kind=="data")header.kind=UploadKind::Data;
        else if(kind=="mod")header.kind=UploadKind::Mod;
        else throw std::runtime_error("unknown resource group");
        const auto length=UploadNumber(path_size);
        if(length==0 || length>512)throw std::runtime_error("invalid resource path length");
        header.path_bytes=static_cast<std::size_t>(length);
    }else throw std::runtime_error("invalid upload command");
    if(in>>extra)throw std::runtime_error("unexpected upload header field");
    for(const auto ch:header.sha256)if(!((ch>='0' && ch<='9') || (ch>='a' && ch<='f')))
        throw std::runtime_error("invalid SHA-256");
    return header;
}
}
