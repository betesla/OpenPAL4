#include "diagnostics/comparison_bounds_trace.h"
#include <cassert>
#include <stdexcept>
#include <string>

int main(int argc,char** argv) {
    if(argc!=2)return 1;
    const std::filesystem::path directory(argv[1]);std::filesystem::create_directories(directory);
    const auto file=directory/("bounds-"+std::to_string(_getpid())+".jsonl");
    std::filesystem::remove(file);
    _putenv_s("PAL4_COMPARE_BOUNDS_TRACE_DIR",directory.string().c_str());
    std::array<std::uint32_t,92> owner{};owner[1]=reinterpret_cast<std::uint32_t>("item101");
    std::array<std::uint32_t,16> atomic{};atomic[7]=1;atomic[8]=2;atomic[9]=3;atomic[10]=4;
    std::array<std::uint32_t,36> frame{},parent{};
    std::array<std::uint32_t,2> clump{};
    frame[4]=101;frame[20]=202;parent[4]=303;parent[20]=404;
    atomic[1]=reinterpret_cast<std::uint32_t>(frame.data());
    atomic[15]=reinterpret_cast<std::uint32_t>(clump.data());
    clump[1]=reinterpret_cast<std::uint32_t>(parent.data());
    std::array<std::uint32_t,4> destination{};std::uint32_t initial=1;unsigned calls=0;
    {
        pal4::ComparisonBoundsTraceScope scope(owner.data(),"test");
        const auto result=pal4::ObserveComparisonBoundsAtomic(reinterpret_cast<std::uint32_t>(atomic.data()),0,initial,destination.data(),[&]{
            ++calls;std::array<std::uint32_t,16> matrix{};matrix[0]=123;
            std::array<std::uint32_t,3> point{1,2,3};
            auto* returned=pal4::ObserveComparisonBoundsPoint(point.data(),point.data(),matrix.data(),[&]{point[0]=9;return point.data();});
            if(returned!=point.data())throw std::runtime_error("point return changed");
            destination={point[0],point[1],point[2],4};initial=0;return 42u;
        });
        if(result!=42 || calls!=1 || initial || destination!=std::array<std::uint32_t,4>{9,2,3,4})return 2;
        const auto& r=pal4::current_bounds_call->atomics[0];
        if(r.point_input!=std::array<std::uint32_t,3>{1,2,3} || r.point_output!=std::array<std::uint32_t,3>{9,2,3} || !r.completed || !r.point_completed || r.matrix[0]!=123)return 3;
        if(r.atomic_local[0]!=101 || r.atomic_ltm[0]!=202 || r.clump_local[0]!=303 || r.clump_ltm[0]!=404)return 10;
        if(frame[4]!=101 || frame[20]!=202 || parent[4]!=303 || parent[20]!=404)return 11;
        for(unsigned i=1;i<33;++i)pal4::ObserveComparisonBoundsAtomic(reinterpret_cast<std::uint32_t>(atomic.data()),0,initial,destination.data(),[&]{++calls;return 42u;});
        if(calls!=33 || pal4::current_bounds_call->count!=32 || pal4::current_bounds_call->dropped!=1)return 4;
    }
    if(pal4::current_bounds_call || pal4::current_bounds_atomic)return 5;
    try {
        pal4::ComparisonBoundsTraceScope scope(owner.data(),"aborted");
        pal4::ObserveComparisonBoundsAtomic(reinterpret_cast<std::uint32_t>(atomic.data()),0,initial,destination.data(),[]{throw std::runtime_error("probe");return 0u;});
        return 6;
    }catch(const std::runtime_error&){}
    if(pal4::current_bounds_call || pal4::current_bounds_atomic)return 7;
    std::ifstream in(file);std::string first,second;std::getline(in,first);std::getline(in,second);
    if(first.find("\"dropped\":1")==std::string::npos || second.find("\"aborted\":1")==std::string::npos || second.find("\"completed\":0")==std::string::npos)return 8;
    _putenv_s("PAL4_COMPARE_BOUNDS_TRACE_DIR","");
    unsigned disabled=0;pal4::ObserveComparisonBoundsAtomic(0,0,initial,nullptr,[&]{++disabled;return 5u;});
    return disabled==1?0:9;
}
