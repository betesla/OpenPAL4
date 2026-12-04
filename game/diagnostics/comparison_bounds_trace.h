#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <exception>
#include <locale>
#include <memory>
#include <utility>
#ifdef _WIN32
#include <process.h>
#endif

namespace pal4 {
// Optional raw diagnostics. No SDK getter or FP operation is invoked here.
inline bool ComparisonBoundsTraceEnabled() {
    const auto* p=std::getenv("PAL4_COMPARE_BOUNDS_TRACE_DIR");return p && *p;
}
template<std::size_t N> inline std::array<std::uint32_t,N> BoundsTraceWords(const void* p) {
    std::array<std::uint32_t,N> words{};if(p)std::memcpy(words.data(),p,N*4u);return words;
}
inline const void* BoundsTracePointer(std::uint32_t p) {
    return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(p));
}
struct ComparisonBoundsAtomicRecord {
    std::uint32_t atomic{},mode{},initial_before{},initial_after{},point_calls{},completed{},point_completed{};
    std::array<std::uint32_t,4> source_before{},source_after{},before{},after{};
    std::array<std::uint32_t,3> point_input{},point_output{};
    std::array<std::uint32_t,16> matrix{};
    // Sampled at the existing point-transform call, after the real SDK getters
    // have updated both LTMs. No additional getter or floating-point work.
    std::uint32_t atomic_frame{},clump_frame{};
    std::array<std::uint32_t,16> atomic_local{},atomic_ltm{},clump_local{},clump_ltm{};
};
struct ComparisonBoundsCall {
    const std::uint32_t* owner{};const char* phase{};
    std::array<char,32> name{};std::array<std::uint32_t,32> before{};
    std::array<ComparisonBoundsAtomicRecord,32> atomics{};unsigned count{},dropped{};
};
inline thread_local ComparisonBoundsCall* current_bounds_call{};
inline thread_local ComparisonBoundsAtomicRecord* current_bounds_atomic{};
template<class Words> inline void WriteBoundsTraceWords(std::ostream& out,const Words& words) {
    out<<'[';bool first=true;for(const auto word:words){if(!first)out<<',';first=false;out<<word;}out<<']';
}
class ComparisonBoundsTraceScope final {
    ComparisonBoundsCall* previous_{};std::unique_ptr<ComparisonBoundsCall> call_;int exceptions_{};
public:
    explicit ComparisonBoundsTraceScope(const std::uint32_t* owner,const char* phase) {
        if(!ComparisonBoundsTraceEnabled() || !owner)return;
        const auto* name=static_cast<const char*>(BoundsTracePointer(owner[1]));
        if(!name || (std::strcmp(name,"item101") && std::strcmp(name,"item102") && std::strcmp(name,"item103")))return;
        call_=std::make_unique<ComparisonBoundsCall>();call_->owner=owner;call_->phase=phase;
        std::memcpy(call_->name.data(),name,std::strlen(name));call_->before=BoundsTraceWords<32>(owner+40);
        previous_=current_bounds_call;current_bounds_call=call_.get();
        exceptions_=std::uncaught_exceptions();
    }
    ComparisonBoundsTraceScope(const ComparisonBoundsTraceScope&)=delete;
    ~ComparisonBoundsTraceScope() noexcept {
        if(!call_)return;
        current_bounds_call=previous_;
        try {
#ifdef _WIN32
            const auto pid=_getpid();
#else
            const auto pid=0;
#endif
            const auto path=std::filesystem::path(std::getenv("PAL4_COMPARE_BOUNDS_TRACE_DIR"))/
                ("bounds-"+std::to_string(pid)+".jsonl");
            std::ofstream out(path,std::ios::app);
            out.imbue(std::locale::classic());
            out<<"{\"name\":\""<<call_->name.data()<<"\",\"phase\":\""<<call_->phase<<"\",\"aborted\":"<<(std::uncaught_exceptions()>exceptions_?1:0)<<",\"dropped\":"<<call_->dropped<<",\"before\":";
            WriteBoundsTraceWords(out,call_->before);out<<",\"after\":";WriteBoundsTraceWords(out,BoundsTraceWords<32>(call_->owner+40));out<<",\"atomics\":[";
            for(unsigned i=0;i<call_->count;++i){
                if(i)out<<',';
                const auto& r=call_->atomics[i];
                out<<"{\"atomic\":"<<r.atomic<<",\"mode\":"<<r.mode<<",\"initial_before\":"<<r.initial_before<<",\"initial_after\":"<<r.initial_after<<",\"point_calls\":"<<r.point_calls<<",\"completed\":"<<r.completed<<",\"point_completed\":"<<r.point_completed;
                const auto field=[&](const char* key,const auto& words){out<<",\""<<key<<"\":";WriteBoundsTraceWords(out,words);};
                field("source_before",r.source_before);field("source_after",r.source_after);field("before",r.before);field("after",r.after);
                out<<",\"atomic_frame\":"<<r.atomic_frame<<",\"clump_frame\":"<<r.clump_frame;
                field("atomic_local",r.atomic_local);field("atomic_ltm",r.atomic_ltm);
                field("clump_local",r.clump_local);field("clump_ltm",r.clump_ltm);
                field("matrix",r.matrix);field("point_input",r.point_input);field("point_output",r.point_output);out<<'}';
            }out<<"]}\n";
        }catch(...){/* Missing diagnostic receipts are a failed observation. */}
    }
};
template<class Invoke> inline auto ObserveComparisonBoundsAtomic(std::uint32_t atomic,std::uint32_t mode,std::uint32_t& initial,std::uint32_t* destination,Invoke&& invoke) {
    auto* call=current_bounds_call;if(!call)return std::forward<Invoke>(invoke)();
    if(call->count==call->atomics.size()){++call->dropped;return std::forward<Invoke>(invoke)();}
    auto& r=call->atomics[call->count++];r.atomic=atomic;r.mode=mode;r.initial_before=initial;
    r.source_before=BoundsTraceWords<4>(BoundsTracePointer(atomic+28));
    // The real initial branch never consumes destination's previous contents.
    if(!initial)r.before=BoundsTraceWords<4>(destination);
    auto* previous=current_bounds_atomic;current_bounds_atomic=&r;
    struct Restore {ComparisonBoundsAtomicRecord* previous;~Restore(){current_bounds_atomic=previous;}} restore{previous};
    auto result=std::forward<Invoke>(invoke)();r.initial_after=initial;r.source_after=BoundsTraceWords<4>(BoundsTracePointer(atomic+28));r.after=BoundsTraceWords<4>(destination);r.completed=1;return result;
}
template<class Invoke> inline auto ObserveComparisonBoundsPoint(void* output,const void* input,const void* matrix,Invoke&& invoke) {
    auto* r=current_bounds_atomic;if(r){
        ++r->point_calls;r->point_input=BoundsTraceWords<3>(input);r->matrix=BoundsTraceWords<16>(matrix);
        const auto atomic=BoundsTraceWords<16>(BoundsTracePointer(r->atomic));
        r->atomic_frame=atomic[1];
        if(r->atomic_frame){
            r->atomic_local=BoundsTraceWords<16>(BoundsTracePointer(r->atomic_frame+16));
            r->atomic_ltm=BoundsTraceWords<16>(BoundsTracePointer(r->atomic_frame+80));
        }
        if(!r->mode && atomic[15]){
            r->clump_frame=BoundsTraceWords<2>(BoundsTracePointer(atomic[15]))[1];
            if(r->clump_frame){
                r->clump_local=BoundsTraceWords<16>(BoundsTracePointer(r->clump_frame+16));
                r->clump_ltm=BoundsTraceWords<16>(BoundsTracePointer(r->clump_frame+80));
            }
        }
    }
    auto result=std::forward<Invoke>(invoke)();if(r){r->point_output=BoundsTraceWords<3>(output);r->point_completed=1;}return result;
}
} // namespace pal4
