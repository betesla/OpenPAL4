#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <locale>
#include <memory>
#include <span>
#include <stdexcept>
#include <process.h>

namespace pal4 {
inline bool ComparisonMovementTraceEnabled(){
    const auto* p=std::getenv("PAL4_COMPARE_MOVEMENT_TRACE_DIR");return p && *p;
}
template<std::size_t N> inline auto MovementTraceWords(const void* p){
    std::array<std::uint32_t,N> v{};if(p)std::memcpy(v.data(),p,N*4u);return v;
}
inline const void* MovementTracePointer(std::uint32_t p){return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(p));}
// Explicit diagnostic filter; no helper ID is given gameplay semantics.
inline bool MovementTraceSelected(std::uint32_t helper){
    if(!ComparisonMovementTraceEnabled() || !helper)return false;
    const auto prefix=MovementTraceWords<23>(MovementTracePointer(helper));
    if(prefix[0]!=0x842ae8u)return false;
    const auto* filter=std::getenv("PAL4_COMPARE_MOVEMENT_TRACE_IDS");
    if(!filter || !*filter)return true;
    while(*filter){
        char* end{};const auto id=std::strtoul(filter,&end,10);
        if(end==filter || (*end && *end!=','))return false;
        if(id==prefix[22])return true;
        filter=*end?end+1:end;
    }return false;
}
struct MovementTraceCandidate {
    std::uint32_t address{};
    std::array<std::uint32_t,42> words{};
};
struct MovementTraceRecord {
    std::uint32_t helper{},sequence{},parent{},scalar{},candidate_count{},captured{};
    const char* phase{};bool dynamic{};
    std::array<std::uint32_t,56> before{};
    std::array<MovementTraceCandidate,128> candidates{};
};
inline thread_local std::uint32_t movement_trace_sequence{},movement_trace_parent{};
class ComparisonMovementTraceScope final {
    std::unique_ptr<MovementTraceRecord> r_;
    const void* output_{};int errors_{};std::uint32_t previous_{};
    template<class T> static void Words(std::ostream& out,const T& words){
        out<<'[';bool first=true;for(auto v:words){if(!first)out<<',';first=false;out<<v;}out<<']';
    }
public:
    ComparisonMovementTraceScope(std::uint32_t helper,const char* phase,float scalar,
        std::span<const std::uint32_t> candidates,bool dynamic,const void* output=nullptr):output_(output){
        if(!MovementTraceSelected(helper))return;
        r_=std::make_unique<MovementTraceRecord>();auto& r=*r_;
        r.helper=helper;r.phase=phase;r.dynamic=dynamic;r.sequence=++movement_trace_sequence;
        previous_=movement_trace_parent;r.parent=previous_;movement_trace_parent=r.sequence;
        std::memcpy(&r.scalar,&scalar,4);r.before=MovementTraceWords<56>(MovementTracePointer(helper));
        r.candidate_count=static_cast<std::uint32_t>(candidates.size());
        for(const auto candidate:candidates){
            if(r.captured==r.candidates.size())break;
            auto& c=r.candidates[r.captured++];c.address=candidate;
            if(dynamic)c.words=MovementTraceWords<42>(MovementTracePointer(candidate));
            else {const auto v=MovementTraceWords<5>(MovementTracePointer(candidate));std::memcpy(c.words.data(),v.data(),sizeof(v));}
        }
        errors_=std::uncaught_exceptions();
    }
    ComparisonMovementTraceScope(const ComparisonMovementTraceScope&)=delete;
    ~ComparisonMovementTraceScope()noexcept{
        if(!r_)return;movement_trace_parent=previous_;
        try{
            const auto& r=*r_;const auto file=std::filesystem::path(std::getenv("PAL4_COMPARE_MOVEMENT_TRACE_DIR"))/
                ("movement-"+std::to_string(_getpid())+".jsonl");
            std::ofstream out(file,std::ios::app);out.imbue(std::locale::classic());
            out<<"{\"sequence\":"<<r.sequence<<",\"parent\":"<<r.parent<<",\"phase\":\""<<r.phase
               <<"\",\"helper\":"<<r.helper<<",\"id\":"<<r.before[22]<<",\"scalar\":"<<r.scalar
               <<",\"aborted\":"<<(std::uncaught_exceptions()>errors_?1:0)
               <<",\"dynamic\":"<<(r.dynamic?"true":"false")<<",\"candidate_count\":"<<r.candidate_count
               <<",\"captured\":"<<r.captured<<",\"before\":";
            Words(out,r.before);out<<",\"after\":";Words(out,MovementTraceWords<56>(MovementTracePointer(r.helper)));
            out<<",\"output\":";if(output_)Words(out,MovementTraceWords<3>(output_));else out<<"null";
            out<<",\"candidates\":[";
            for(unsigned i=0;i<r.captured;++i){if(i)out<<',';out<<"{\"address\":"<<r.candidates[i].address<<",\"words\":";Words(out,r.candidates[i].words);out<<'}';}
            out<<"]}\n";
        }catch(...){/* Absent/truncated evidence fails diagnostic acceptance. */}
    }
};
} // namespace pal4
