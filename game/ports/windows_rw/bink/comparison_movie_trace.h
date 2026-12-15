#pragma once

#include "ports/windows_rw/bink/native_bink_decoder.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <ostream>

namespace pal4 {

// Explicit comparison-only call provenance. Record performs bounded POD copies
// only; the existing snapshot caller owns all serialization. Phase pointers must
// refer to string literals. Frame/a/b are phase-specific diagnostic values;
// decoder_info distinguishes real FrameInfo fields from outer-frame state data.
class ComparisonMovieTrace final {
public:
    static constexpr std::uint32_t kCapacity=8192u;
    explicit ComparisonMovieTrace(bool enabled) noexcept : enabled_(enabled) {}
    [[nodiscard]] bool Enabled() const noexcept { return enabled_; }
    void Record(const char* phase,std::uint32_t owner,std::uint32_t frame,
                std::uint32_t a=0u,std::uint32_t b=0u) noexcept {
        if(auto* record=Append())*record={phase,owner,frame,a,b};
    }
    void RecordInfo(const char* phase,std::uint32_t owner,NativeBinkFrameInfo info,
                    std::uint32_t caller=0u,std::uint32_t flags=0u) noexcept {
        if(auto* record=Append())
            *record={phase,owner,info.frame_number,info.width,info.height,
                     caller,info.frame_count,flags,true};
    }
    void Write(std::ostream& out) const {
        out<<"{\"enabled\":"<<(enabled_?"true":"false")
           <<",\"capacity\":"<<kCapacity<<",\"attempted\":"<<attempted_
           <<",\"dropped\":"<<dropped_<<",\"records\":[";
        for(std::uint32_t index=0u;index<count_;++index){
            if(index)out<<',';
            const auto& record=records_[index];
            out<<"{\"sequence\":"<<index<<",\"phase\":"<<std::quoted(record.phase)
               <<",\"owner\":"<<record.owner<<",\"frame\":"<<record.frame
               <<",\"a\":"<<record.a<<",\"b\":"<<record.b
               <<",\"caller\":"<<record.caller<<",\"frame_count\":"<<record.frame_count
               <<",\"flags\":"<<record.flags
               <<",\"decoder_info\":"<<(record.decoder_info?"true":"false")<<'}';
        }
        out<<"]}";
    }
private:
    struct RecordEntry {
        const char* phase{};
        std::uint32_t owner{},frame{},a{},b{},caller{},frame_count{},flags{};
        bool decoder_info{};
    };
    RecordEntry* Append() noexcept {
        if(!enabled_)return nullptr;
        ++attempted_;
        if(count_==kCapacity){++dropped_;return nullptr;}
        return &records_[count_++];
    }
    bool enabled_{};
    std::uint32_t count_{};
    std::uint64_t attempted_{},dropped_{};
    std::array<RecordEntry,kCapacity> records_{};
};

inline ComparisonMovieTrace& GetComparisonMovieTrace() {
    static ComparisonMovieTrace trace([]{
        const auto* value=std::getenv("PAL4_COMPARE_FRAME_GATE");
        return value && value[0]=='1' && value[1]=='\0';
    }());
    return trace;
}

} // namespace pal4
