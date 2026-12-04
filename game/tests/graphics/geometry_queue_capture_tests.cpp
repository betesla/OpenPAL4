#include "core/effects/geometry_queue_order.h"
#include <bit>
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("expected original queue capture binary");
    std::ifstream in(argv[1],std::ios::binary);const auto word=[&]{std::uint32_t v{};in.read(reinterpret_cast<char*>(&v),4);if(!in)throw std::runtime_error("truncated original queue capture");return v;};
    const auto cases=word();if(!cases||cases>64)throw std::runtime_error("invalid case count");
    for(unsigned c=0;c<cases;++c){const auto role=word(),count=word();if(count>1000000)throw std::runtime_error("unbounded queue capture");std::vector<pal4::portable::GeometryQueueEntry> entries;
        for(unsigned i=0;i<count;++i){const auto id=word(),bits=word();entries.push_back({id,std::bit_cast<float>(bits)});}
        std::vector<std::uint32_t> expected;for(unsigned i=0;i<count;++i)expected.push_back(word());
        if(pal4::portable::OriginalGeometryQueueOrder(entries)!=expected)throw std::runtime_error("captured original callback order differs");
        std::cout<<"original queue="<<role<<" entries="<<count<<" callback order exact\n";
    }
    if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("trailing queue capture");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
