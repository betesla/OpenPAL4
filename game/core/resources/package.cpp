#include "core/base/frame_profile.h"
#include "core/resources/package.h"
#include "core/resources/read_reserve.h"
#include "core/resources/package_archive_index.h"
#include "core/resources/package_tea.h"
#include <minilzo.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
void PackageReader::ReadAt(std::uint64_t offset,std::span<std::uint8_t> output) {
    profile::Scope timing("cpk.stream_read");
    if(offset>file_bytes_ || output.size()>file_bytes_-offset)
        throw std::runtime_error("package read outside archive");
    stream_.clear();stream_.seekg(static_cast<std::streamoff>(base_+offset));
    if(!stream_ || !stream_.read(reinterpret_cast<char*>(output.data()),static_cast<std::streamsize>(output.size())))
        throw std::runtime_error("truncated package read");
}
namespace {
std::uint32_t Word(std::span<const std::uint8_t> bytes,std::size_t offset) {
    return std::uint32_t(bytes[offset]) | (std::uint32_t(bytes[offset+1])<<8) |
        (std::uint32_t(bytes[offset+2])<<16) | (std::uint32_t(bytes[offset+3])<<24);
}
}
PackageReader::PackageReader(std::istream& stream):stream_(stream) {
    stream_.clear();stream_.seekg(0,std::ios::end);
    const auto end=stream_.tellg();
    if(end<0)throw std::runtime_error("cannot determine package size");
    file_bytes_=static_cast<std::uint64_t>(end);
    Mount();
}
PackageReader::PackageReader(PackageReader& outer,std::string_view member):stream_(outer.stream_) {
    const auto file=outer.Find(member);
    if(!file || file->codec!=1 || file->encryption || file->decoded_bytes>file->packed_bytes)
        throw std::runtime_error("invalid embedded package: "+std::string(member));
    base_=outer.base_+file->offset;
    file_bytes_=file->decoded_bytes;
    Mount();
}
void PackageReader::Mount() {
    profile::Scope timing("cpk.mount");
    if(file_bytes_<128)throw std::runtime_error("truncated package header");
    auto header=state_.WritableBytes(8,128);ReadAt(0,header);
    if(Word(header,0)!=0x1a545352u)throw std::runtime_error("invalid RST package magic");
    const auto capacity=Word(header,16),count=Word(header,32);
    if(capacity>32768 || count>capacity)throw std::runtime_error("invalid package table count");
    const auto bytes=std::size_t(capacity)*32;
    if(bytes>file_bytes_-128)throw std::runtime_error("truncated package table");
    // Original Package_Open decrypts the full zero-filled 1 MiB table,
    // even when fewer table records are stored in the file (IDA 0x793747).
    auto table=state_.WritableBytes(136,0x100000);
    ReadAt(128,table.first(bytes));
    (void)PackageTea::DecryptArchiveTable(table);
    crc_.InitializeTable();
    std::uint32_t previous=0;
    for(std::uint32_t i=0;i<count;++i) {
        const auto hash=state_.ReadWord(136+i*32);
        if(i && hash<previous)throw std::runtime_error("unsorted package index");
        previous=hash;
    }
}
std::optional<PackageMember> PackageReader::Find(std::string_view name) const {
    if(name.find('\0')!=std::string_view::npos)throw std::invalid_argument("NUL in package member");
    const auto index=PackageArchiveIndex::FindByName(state_,std::string(name).c_str(),crc_);
    if(index<0)return {};
    const auto record=136+static_cast<std::uint32_t>(index)*32;
    if(state_.ReadWord(record+4)&2)throw std::runtime_error("package member is a directory");
    PackageMember result{state_.ReadWord(record+12),state_.ReadWord(record+16),
        state_.ReadWord(record+20),state_.ReadWord(record+28),
        static_cast<std::uint16_t>(state_.ReadWord(record+4)>>16)};
    if(result.offset<128+std::uint64_t(state_.ReadWord(24))*32 || result.offset>file_bytes_ ||
       result.packed_bytes>file_bytes_-result.offset)throw std::runtime_error("package member range outside file");
    return result;
}
std::vector<std::string> PackageReader::ListFiles() {
    std::vector<std::string> result;
    for(std::uint32_t i=0;i<state_.ReadWord(40);++i) {
        const auto r=136+i*32,flags=state_.ReadWord(r+4);
        if(!(flags&1) || (flags&0x12))continue;
        const auto offset=std::uint64_t(state_.ReadWord(r+12))+state_.ReadWord(r+16);
        const auto size=state_.ReadWord(r+24);
        if(!size || size>=324 || offset>file_bytes_ || size>file_bytes_-offset)
            throw std::runtime_error("invalid package filename range");
        std::vector<std::uint8_t> bytes(size);ReadAt(offset,bytes);
        const auto end=std::find(bytes.begin(),bytes.end(),0);
        result.emplace_back(bytes.begin(),end);
    }
    return result;
}
std::vector<PackageEntryInfo> PackageReader::ListEntries() {
    std::vector<PackageEntryInfo> result;
    for(std::uint32_t i=0;i<state_.ReadWord(40);++i) {
        const auto r=136+i*32,flags=state_.ReadWord(r+4);
        if(!(flags&1) || (flags&0x10))continue;
        PackageEntryInfo entry{state_.ReadWord(r),state_.ReadWord(r+8),{},bool(flags&2)};
        const auto size=state_.ReadWord(r+24);
        // Directory records need no payload. Preserve an absent name instead
        // of pretending their hashes identify a guessed directory string.
        if(size || !entry.directory){
            const auto offset=std::uint64_t(state_.ReadWord(r+12))+state_.ReadWord(r+16);
            if(!size || size>=324 || offset>file_bytes_ || size>file_bytes_-offset)
                throw std::runtime_error("invalid package entry filename range");
            std::vector<std::uint8_t> bytes(size);ReadAt(offset,bytes);
            entry.name.assign(bytes.begin(),std::find(bytes.begin(),bytes.end(),0));
        }
        result.push_back(std::move(entry));
    }
    return result;
}
std::vector<std::uint8_t> PackageReader::Read(std::string_view name,std::size_t limit) {
    if(auto mounted=gameResources.open(name))return mounted.bytes(limit);
    const auto member=Find(name);
    if(!member)throw std::runtime_error("package member missing: "+std::string(name));
    return ReadMember(*member,limit);
}
std::optional<std::vector<std::uint8_t>> PackageReader::ReadIfPresent(std::string_view name,std::size_t limit) {
    if(auto mounted=gameResources.open(name))return mounted.bytes(limit);
    const auto member=Find(name);
    if(!member)return {};
    return ReadMember(*member,limit);
}
std::vector<std::uint8_t> PackageReader::ReadMember(const PackageMember& member,std::size_t limit) {
    profile::Scope timing("cpk.read_decode_decrypt");
    if(member.decoded_bytes>limit)throw std::length_error("package member exceeds read limit");
    if(member.codec!=1 && member.codec!=2)throw std::runtime_error("unsupported package codec");
    reserve::Buffer output(member.codec==1?reserve::whole:reserve::decoded,member.decoded_bytes);
    auto& data=output.bytes;
    if(member.codec==1) {
        if(member.decoded_bytes>member.packed_bytes)throw std::runtime_error("invalid raw package member size");
        ReadAt(member.offset,data);
    } else {
        if(member.packed_bytes>limit)throw std::length_error("packed member exceeds read limit");
        reserve::Buffer compressed(reserve::packed,member.packed_bytes);
        auto& packed=compressed.bytes;
        ReadAt(member.offset,packed);
        profile::Scope decompress("cpk.lzo");
        lzo_uint size=static_cast<lzo_uint>(data.size());
        if(lzo1x_decompress_safe(packed.data(),static_cast<lzo_uint>(packed.size()),data.data(),&size,nullptr)!=LZO_E_OK || size!=data.size())
            throw std::runtime_error("invalid LZO package member");
    }
    if(member.encryption) {
        profile::Scope decrypt("cpk.decrypt");
        if(PackageTea::DecryptBytes(data,PackageTea::PackageKeyWords())!=0)
            throw std::runtime_error("invalid encrypted package member");
    }
    profile::Package(data.size());
    return output.take();
}
std::size_t PackageReader::ReadRaw(std::string_view name,std::uint64_t position,std::span<std::uint8_t> output){
    if(auto mounted=gameResources.open(name))return mounted.read(position,output);
    const auto member=Find(name);if(!member)throw std::runtime_error("package member missing: "+std::string(name));
    return ReadRawMember(*member,position,output);
}
std::size_t PackageReader::ReadRawMember(const PackageMember& member,std::uint64_t position,std::span<std::uint8_t> output){
    if(member.codec!=1 || member.encryption)throw std::runtime_error("package member is not raw plaintext");
    if(member.decoded_bytes>member.packed_bytes || position>member.decoded_bytes)throw std::runtime_error("invalid raw member read range");
    const auto count=std::min(output.size(),std::size_t(member.decoded_bytes-position));
    if(count){ReadAt(std::uint64_t(member.offset)+position,output.first(count));}
    profile::Package(count);
    return count;
}
std::size_t PackageReader::CopyTo(std::string_view name,std::ostream& output,std::size_t limit){
    if(auto mounted=gameResources.open(name)){
        if(mounted.size>limit)throw std::length_error("mounted resource exceeds copy limit");
        std::array<std::uint8_t,65536> buffer{};
        std::size_t copied=0;
        while(copied<mounted.size){
            const auto n=mounted.read(copied,buffer);
            output.write(reinterpret_cast<const char*>(buffer.data()),static_cast<std::streamsize>(n));
            if(!output)throw std::runtime_error("mounted resource copy failed");
            copied+=n;
        }
        return copied;
    }
    const auto member=Find(name);
    if(!member)throw std::runtime_error("package member missing: "+std::string(name));
    if(member->decoded_bytes>limit)throw std::length_error("package member exceeds copy limit");
    if(member->codec==1 && !member->encryption){
        if(member->decoded_bytes>member->packed_bytes)throw std::runtime_error("invalid raw package member size");
        std::array<std::uint8_t,65536> buffer{};std::size_t copied=0;
        while(copied<member->decoded_bytes){
            const auto count=std::min(buffer.size(),std::size_t(member->decoded_bytes)-copied);
            ReadAt(std::uint64_t(member->offset)+copied,std::span(buffer).first(count));
            output.write(reinterpret_cast<const char*>(buffer.data()),static_cast<std::streamsize>(count));
            if(!output)throw std::runtime_error("package copy output failed");
            copied+=count;
        }
    }else{
        const auto data=Read(name,limit);
        output.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()));
        if(!output)throw std::runtime_error("package copy output failed");
    }
    return member->decoded_bytes;
}
PackageMemberStream::PackageMemberStream(PackageReader& package,std::string member,std::size_t memory_limit):package_(package){
    mounted_=gameResources.open(member);
    if(mounted_){size_=mounted_.size;return;}
    const auto info=package_.Find(member);if(!info)throw std::runtime_error("package member missing: "+member);
    member_=*info;
    size_=info->decoded_bytes;in_memory_=info->codec!=1 || info->encryption;
    if(in_memory_)data_=package_.Read(member,memory_limit);
    else if(info->decoded_bytes>info->packed_bytes)throw std::runtime_error("invalid raw package member size");
}
std::size_t PackageMemberStream::Read(std::span<std::uint8_t> output){
    if(mounted_){const auto n=mounted_.read(position_,output);position_+=n;return n;}
    const auto count=std::min(output.size(),static_cast<std::size_t>(size_-position_));
    if(in_memory_)std::copy_n(data_.begin()+static_cast<std::size_t>(position_),count,output.begin());
    else if(count)package_.ReadRawMember(member_,position_,output.first(count));
    position_+=count;return count;
}
void PackageMemberStream::Seek(std::uint64_t position){if(position>size_)throw std::out_of_range("package stream seek outside member");position_=position;}
} // namespace pal4::portable
