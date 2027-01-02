#pragma once
#include "core/session/session_probe_files.h"

namespace pal4::portable {

// Bind only to the non-live player. Startup, crash recovery, saves, QA status
// and explicit profiling outputs keep their own independent file semantics.
class BufferedPlayerDiagnostics final:private std::streambuf {
public:
    static constexpr std::size_t logBytes=128*1024;

    BufferedPlayerDiagnostics(SessionProbeFiles& snapshots,const std::string& directory,
                              std::ostream& trace,bool enabled)
        :snapshots_(snapshots),directory_(directory),trace_(trace){
        if(!enabled || !trace || !snapshots_.Defer())return;
        active_=true;
        bytes_.reset(new(std::nothrow) char[logBytes]);
        if(!bytes_)return;
        setp(bytes_.get(),bytes_.get()+logBytes);
        original_=trace_.rdbuf(this);
    }
    BufferedPlayerDiagnostics(const BufferedPlayerDiagnostics&)=delete;
    BufferedPlayerDiagnostics& operator=(const BufferedPlayerDiagnostics&)=delete;
    ~BufferedPlayerDiagnostics() noexcept override {
        if(!active_)return;
        if(original_){
            try{Drain();}catch(...){failed_=true;}
            trace_.rdbuf(original_);
        }
        const auto stats=snapshots_.Export(directory_);
        try{
            trace_<<"session diagnostics snapshots="<<stats.captured
                  <<" files="<<stats.saved<<" skipped="<<stats.skipped
                  <<" export_errors="<<stats.failed<<" peak_bytes="<<stats.peak
                  <<" full_log_blocks="<<blocks_<<" log_error="<<failed_<<std::endl;
        }catch(...){}
    }
private:
    // Keep every byte in order. A full block drains to the real log rather
    // than growing without bound or silently dropping the start of a session.
    bool Drain(){
        const auto n=pptr()-pbase();
        setp(bytes_.get(),bytes_.get()+logBytes);
        if(n && original_->sputn(pbase(),n)!=n)failed_=true;
        return !failed_;
    }
    int_type overflow(int_type c) override {
        ++blocks_;
        if(!Drain())return traits_type::eof();
        if(!traits_type::eq_int_type(c,traits_type::eof()))sputc(traits_type::to_char_type(c));
        return traits_type::not_eof(c);
    }
    // std::endl and std::flush finish a diagnostic line, not an SD transaction.
    int sync() override {return 0;}

    SessionProbeFiles& snapshots_;
    const std::string& directory_;
    std::ostream& trace_;
    std::unique_ptr<char[]> bytes_;
    std::streambuf* original_{};
    std::size_t blocks_{};
    bool active_{},failed_{};
};
} // namespace pal4::portable
