#include "core/compat/rw_math_compat.h"
#include <array>
#include <bit>
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("expected public SDK sphere golden");
    std::ifstream in(argv[1],std::ios::binary);std::uint32_t count{};in.read(reinterpret_cast<char*>(&count),4);if(!in||!count||count>100000)throw std::runtime_error("invalid golden header");
    std::size_t mismatches{};
    for(std::uint32_t i=0;i<count;++i){std::array<std::uint32_t,25> words{};in.read(reinterpret_cast<char*>(words.data()),sizeof(words));if(!in)throw std::runtime_error("truncated sphere golden");
        std::array<float,16> matrix{};std::array<float,4> local{};for(unsigned c=0;c<16;++c)matrix[c]=std::bit_cast<float>(words[c]);for(unsigned c=0;c<4;++c)local[c]=std::bit_cast<float>(words[17+c]);
        const auto value=pal4::portable::rw_math::TransformSphere(matrix,words[16],local);
        for(unsigned c=0;c<4;++c)if(std::bit_cast<std::uint32_t>(value[c])!=words[21+c]){if(mismatches<8)std::cerr<<"sphere="<<i<<" component="<<c<<" actual="<<std::bit_cast<std::uint32_t>(value[c])<<" expected="<<words[21+c]<<'\n';++mismatches;}
    }
    if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("trailing sphere golden");
    std::cout<<"public SDK sphere components="<<count*4<<" mismatches="<<mismatches<<'\n';return mismatches?1:0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
