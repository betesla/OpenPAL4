#include "core/base/gbk.h"
#include <array>
#include <cstdint>
#include <stdexcept>
namespace pal4::portable {
namespace {
constexpr std::array<std::uint16_t,126*190> mapping={
#include "cp936_table.inc"
};
void Append(std::string& output,std::uint32_t point) {
    if(point<128)output+=static_cast<char>(point);
    else if(point<0x800){output+=static_cast<char>(0xc0|(point>>6));output+=static_cast<char>(0x80|(point&63));}
    else {output+=static_cast<char>(0xe0|(point>>12));output+=static_cast<char>(0x80|((point>>6)&63));output+=static_cast<char>(0x80|(point&63));}
}
}
std::string DecodeGbk(std::string_view input) {
    std::string output;output.reserve(input.size());
    for(std::size_t i=0;i<input.size();) {
        const auto lead=static_cast<unsigned char>(input[i++]);
        if(lead<128){Append(output,lead);continue;}
        if(lead==0x80){Append(output,0x20ac);continue;}
        if(lead<0x81 || lead>0xfe || i==input.size())throw std::runtime_error("invalid or truncated CP936 lead");
        const auto trail=static_cast<unsigned char>(input[i++]);
        if(trail<0x40 || trail>0xfe || trail==0x7f)throw std::runtime_error("invalid CP936 trail");
        const auto point=mapping[(lead-0x81)*190+trail-0x40-(trail>0x7f)];
        if(!point)throw std::runtime_error("unmapped CP936 pair");
        Append(output,point);
    }
    return output;
}
std::string EncodeGbk(std::string_view input) {
    static const auto reverse=[] {
        std::array<std::uint16_t,65536> result{};
        for(std::size_t i=0;i<mapping.size();++i){
            const auto point=mapping[i];
            if(point && !result[point]){
                const auto lead=static_cast<std::uint16_t>(0x81u+i/190u);
                const auto index=i%190u;
                const auto trail=static_cast<std::uint16_t>(0x40u+index+(index>=63u));
                result[point]=static_cast<std::uint16_t>((lead<<8)|trail);
            }
        }
        return result;
    }();
    std::string output;output.reserve(input.size());
    for(std::size_t i=0;i<input.size();){
        const auto lead=static_cast<unsigned char>(input[i++]);
        std::uint32_t point{};unsigned count{};
        if(lead<0x80){output+=static_cast<char>(lead);continue;}
        if(lead>=0xc2 && lead<=0xdf){point=lead&0x1f;count=1;}
        else if(lead>=0xe0 && lead<=0xef){point=lead&0x0f;count=2;}
        else if(lead>=0xf0 && lead<=0xf4){point=lead&0x07;count=3;}
        else throw std::runtime_error("invalid UTF-8 lead");
        if(input.size()-i<count)throw std::runtime_error("truncated UTF-8 sequence");
        for(unsigned n=0;n<count;++n){const auto c=static_cast<unsigned char>(input[i++]);if((c&0xc0)!=0x80)throw std::runtime_error("invalid UTF-8 continuation");point=(point<<6)|(c&0x3f);}
        if((count==2 && point<0x800) || (count==3 && point<0x10000) ||
           (point>=0xd800 && point<=0xdfff) || point>0x10ffff)
            throw std::runtime_error("invalid UTF-8 scalar");
        if(point==0x20ac){output+=static_cast<char>(0x80);continue;}
        if(point>=reverse.size() || !reverse[point])throw std::runtime_error("Unicode character is not representable in CP936");
        const auto value=reverse[point];output+=static_cast<char>(value>>8);output+=static_cast<char>(value&0xff);
    }
    return output;
}
}
