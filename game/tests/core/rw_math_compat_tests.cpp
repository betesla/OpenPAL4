#include "core/compat/rw_math_compat.h"
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv) try {
    using namespace pal4::portable::rw_math;
    if(argc!=2 && argc!=3)throw std::runtime_error("expected SDK golden binary [point golden binary]");
    std::ifstream in(argv[1],std::ios::binary);
    if(!in)throw std::runtime_error("cannot read SDK golden binary");
    std::array<std::uint32_t,12> row{};
    std::size_t count{},failures{};
    while(in.read(reinterpret_cast<char*>(row.data()),sizeof(row))) {
        Vector3 value{std::bit_cast<float>(row[0]),std::bit_cast<float>(row[1]),std::bit_cast<float>(row[2])},out{};
        const auto result=Normalize(out,value);
        const std::array<std::uint32_t,5> actual{std::bit_cast<std::uint32_t>(Length(value)),std::bit_cast<std::uint32_t>(result.length),std::bit_cast<std::uint32_t>(out[0]),std::bit_cast<std::uint32_t>(out[1]),std::bit_cast<std::uint32_t>(out[2])};
        bool mismatch=result.zero_length_error!=(row[8]==1 && row[9]==25);
        mismatch|=std::bit_cast<std::uint32_t>(Sqrt(value[0]))!=row[10];
        mismatch|=std::bit_cast<std::uint32_t>(InvSqrt(value[0]))!=row[11];
        for(std::size_t i=0;i<actual.size();++i)mismatch|=actual[i]!=row[i+3];
        auto inplace=value;const auto alias_result=Normalize(inplace,inplace);
        mismatch|=alias_result.zero_length_error!=result.zero_length_error || std::bit_cast<std::uint32_t>(alias_result.length)!=row[4];
        for(std::size_t i=0;i<3;++i)mismatch|=std::bit_cast<std::uint32_t>(inplace[i])!=row[i+5];
        if(mismatch){if(failures<10){std::cerr<<"mismatch "<<count<<" input "<<row[0]<<','<<row[1]<<','<<row[2]<<" actual";for(auto v:actual)std::cerr<<' '<<v;std::cerr<<" expected";for(std::size_t i=3;i<8;++i)std::cerr<<' '<<row[i];std::cerr<<'\n';}++failures;}
        ++count;
    }
    if(!in.eof() || in.gcount()!=0 || count==0)throw std::runtime_error("truncated or empty SDK golden binary");
    std::cout<<"SDK cases="<<count<<" mismatches="<<failures<<'\n';
    if(argc==3) {
        std::ifstream points(argv[2],std::ios::binary);std::uint32_t size{};
        points.read(reinterpret_cast<char*>(&size),sizeof(size));
        if(!points || !size || size>100000)throw std::runtime_error("invalid point golden header");
        std::size_t point_failures{};
        for(std::uint32_t i=0;i<size;++i) {
            std::array<std::uint32_t,23> words{};
            if(!points.read(reinterpret_cast<char*>(words.data()),sizeof(words)))throw std::runtime_error("truncated point golden");
            std::array<float,16> matrix{};Vector3 point{};
            for(std::size_t j=0;j<16;++j)matrix[j]=std::bit_cast<float>(words[j]);
            for(std::size_t j=0;j<3;++j)point[j]=std::bit_cast<float>(words[16+j]);
            const auto result=TransformPoint(matrix,point);
            for(std::size_t j=0;j<3;++j)if(std::bit_cast<std::uint32_t>(result[j])!=words[20+j])++point_failures;
        }
        std::cout<<"SDK point components="<<size*3<<" mismatches="<<point_failures<<'\n';
        failures+=point_failures;
    }
    return failures?1:0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
