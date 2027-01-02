#pragma once
#include "core/resources/package_name_crc.h"
#include "core/resources/package_tea.h"
#include <minilzo.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace pal4::test::package {
inline void Put(std::string& bytes,std::size_t offset,std::uint32_t value) {
    for(unsigned b=0;b<4;++b)bytes[offset+b]=static_cast<char>(value>>(b*8));
}
// Fixture writer only: inverse of the shared block TEA reader.
inline void Encrypt(std::string& bytes,std::size_t offset,std::size_t count=1024) {
    std::vector<std::uint32_t> w(count);
    for(std::size_t i=0;i<w.size();++i)for(unsigned b=0;b<4;++b)
        w[i]|=std::uint32_t(static_cast<unsigned char>(bytes[offset+i*4+b]))<<(b*8);
    auto key=PackageTea::PackageKeyWords();std::uint32_t sum=0,z=w.back();
    for(unsigned round=0;round<6+52/count;++round) {
        sum+=0x9e3779b9u;const auto e=(sum>>2)&3;
        for(std::size_t p=0;p<w.size();++p) {
            const auto y=w[(p+1)%w.size()];
            z=w[p]+=(((z>>5)^(y<<2))+((y>>3)^(z<<4)))^((sum^y)+(key[(p&3)^e]^z));
        }
    }
    for(std::size_t i=0;i<w.size();++i)Put(bytes,offset+i*4,w[i]);
}
inline std::string Fixture(unsigned codec=1,bool encrypted=false,bool broken=false,std::string payload="ID3test!",
                           const std::string& name="p23.mp3") {
    constexpr std::uint32_t table=0x100000,offset=128+table;
    const auto decoded=static_cast<std::uint32_t>(payload.size());
    if(encrypted)Encrypt(payload,0,2);
    if(codec==2) {
        std::vector<lzo_byte> packed(128),work(LZO1X_1_MEM_COMPRESS);lzo_uint size=packed.size();
        if(lzo1x_1_compress(reinterpret_cast<const lzo_byte*>(payload.data()),payload.size(),packed.data(),&size,work.data())!=LZO_E_OK)
            throw std::runtime_error("fixture compression failed");
        payload.assign(packed.begin(),packed.begin()+size);
        if(broken)payload[0]=0;
    }
    std::string b(offset+payload.size()+name.size()+1,'\0');Put(b,0,0x1a545352);Put(b,16,32768);Put(b,32,1);
    PackageNameCrc crc;crc.InitializeTable();Put(b,128,crc.Compute(reinterpret_cast<const std::uint8_t*>(name.c_str())));
    Put(b,132,(codec<<16)|1);Put(b,140,offset);Put(b,144,static_cast<std::uint32_t>(payload.size()));Put(b,148,decoded);
    Put(b,152,static_cast<std::uint32_t>(name.size()+1));Put(b,156,encrypted?1:0);
    b.replace(offset,payload.size(),payload);b.replace(offset+payload.size(),name.size(),name);
    Encrypt(b,128);Encrypt(b,128+table-4097);return b;
}
} // namespace pal4::test::package
