#include "ui/game/dialog_layout.h"
#include <stdexcept>
namespace pal4::portable {
std::u32string DecodeDialogUtf8(std::string_view source){
    std::u32string result;
    for(std::size_t i=0;i<source.size();){
        const auto first=static_cast<unsigned char>(source[i++]);
        unsigned remaining{};char32_t value{},minimum{};
        if(first<0x80)value=first;
        else if(first>=0xc2 && first<=0xdf){remaining=1;value=first&31;minimum=0x80;}
        else if(first>=0xe0 && first<=0xef){remaining=2;value=first&15;minimum=0x800;}
        else if(first>=0xf0 && first<=0xf4){remaining=3;value=first&7;minimum=0x10000;}
        else throw std::invalid_argument("invalid dialogue UTF-8 lead");
        if(remaining>source.size()-i)throw std::invalid_argument("truncated dialogue UTF-8");
        while(remaining--){const auto next=static_cast<unsigned char>(source[i++]);if((next&0xc0)!=0x80)throw std::invalid_argument("invalid dialogue UTF-8 continuation");value=(value<<6)|(next&63);}
        if(value<minimum || value>0x10ffff || (value>=0xd800 && value<=0xdfff) || value==0)throw std::invalid_argument("invalid dialogue Unicode scalar");
        result.push_back(value);
    }
    return result;
}
std::string EncodeDialogUtf8(std::u32string_view source){
    std::string result;
    for(auto value:source){
        if(value==0 || value>0x10ffff || (value>=0xd800 && value<=0xdfff))throw std::invalid_argument("invalid dialogue Unicode scalar");
        if(value<0x80)result.push_back(char(value));
        else if(value<0x800){result.push_back(char(0xc0|(value>>6)));result.push_back(char(0x80|(value&63)));}
        else if(value<0x10000){result.push_back(char(0xe0|(value>>12)));result.push_back(char(0x80|((value>>6)&63)));result.push_back(char(0x80|(value&63)));}
        else{result.push_back(char(0xf0|(value>>18)));result.push_back(char(0x80|((value>>12)&63)));result.push_back(char(0x80|((value>>6)&63)));result.push_back(char(0x80|(value&63)));}
    }
    return result;
}
}
