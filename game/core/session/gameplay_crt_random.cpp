#include "core/session/gameplay_crt_random.h"
#include "diagnostics/comparison_crt_input.h"
#include <array>
#include <ctime>
#include <ostream>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
namespace pal4::portable {
struct GameplayCrtRandom::Impl {
    // VC6 single-thread CRT has a uint32 state, a=0x343FD, c=0x269EC3,
    // modulo2^32. m=0 requests that modulus from the standard engine.
    using Engine=std::linear_congruential_engine<std::uint32_t,214013u,2531011u,0u>;
    Engine engine{1};GameplayCrtRandomSnapshot state;TimeSource clock;
    ComparisonCrtInput comparison_input;
    bool input_configured{};
    struct Event {bool seed;CrtRandomSite site;std::uint32_t before,after,value,raw_value;std::uint64_t draw,seeds;};
    std::array<Event,128> trace{};std::size_t next{},size{};bool tracing{};
    explicit Impl(TimeSource source):clock(std::move(source)) {
        if(!clock)clock=[] {return static_cast<std::uint32_t>(std::time(nullptr));};
    }
    void Record(bool seed,CrtRandomSite site,std::uint32_t before,std::uint32_t value,std::uint32_t raw) noexcept {
        if(!tracing)return;
        trace[next]={seed,site,before,state.state,value,raw,state.draws,state.seeds};
        next=(next+1)%trace.size();if(size<trace.size())++size;
    }
};
GameplayCrtRandom::GameplayCrtRandom(TimeSource clock):impl_(std::make_unique<Impl>(std::move(clock))){}
GameplayCrtRandom::~GameplayCrtRandom()=default;
unsigned GameplayCrtRandom::Time(){++impl_->state.time_reads;return impl_->clock();}
void GameplayCrtRandom::Seed(unsigned seed){Seed(seed,CrtRandomSite::particle);}
int GameplayCrtRandom::Next15(){return Next15(CrtRandomSite::particle);}
void GameplayCrtRandom::Seed(std::uint32_t seed,CrtRandomSite site) {
    auto& s=*impl_;const auto before=s.state.state;s.engine.seed(seed);
    s.state.state=s.state.seed=seed;++s.state.seeds;s.state.draws_since_seed=0;
    s.Record(true,site,before,seed,seed);
}
int GameplayCrtRandom::Next15(CrtRandomSite site) {
    auto& s=*impl_;const auto before=s.state.state;s.state.state=s.engine();
    ++s.state.draws;++s.state.draws_since_seed;
    const auto raw=(s.state.state>>16u)&32767u;
    const auto value=s.comparison_input.Apply(static_cast<int>(raw));
    s.Record(false,site,before,static_cast<std::uint32_t>(value),raw);
    return value;
}
GameplayCrtRandomSnapshot GameplayCrtRandom::Snapshot() const noexcept{return impl_->state;}
void GameplayCrtRandom::SetTracing(bool enabled){
    if(!enabled && impl_->comparison_input.Enabled())
        throw std::logic_error("controlled CRT input requires tracing for its whole lifetime");
    impl_->tracing=enabled;
}
void GameplayCrtRandom::ConfigureComparisonInput(unsigned value,bool scripted){
    auto& s=*impl_;
    if(s.input_configured || s.state.time_reads || s.state.seeds || s.state.draws)
        throw std::logic_error("controlled CRT input must be configured once before owner use");
    const auto text=std::to_string(value);
    const auto parsed=ComparisonCrtInput::Parse(text.c_str(),scripted,s.tracing);
    s.comparison_input=parsed;s.input_configured=true;
}
std::optional<unsigned> GameplayCrtRandom::ComparisonInputValue()const noexcept{
    return impl_->comparison_input.Enabled()?std::optional<unsigned>{impl_->comparison_input.Value()}:std::nullopt;
}
void GameplayCrtRandom::WriteReport(std::ostream& output,bool include_trace) const {
    const auto& s=*impl_;const auto& state=s.state;
    output<<"{\"generator\":\"original_crt15\",\"state\":"<<state.state<<",\"seed\":"<<state.seed
        <<",\"seeds\":"<<state.seeds<<",\"draws\":"<<state.draws<<",\"draws_since_seed\":"<<state.draws_since_seed
        <<",\"time_reads\":"<<state.time_reads<<",\"tracing\":"<<(s.tracing?"true":"false")
        <<",\"comparison_input\":{\"enabled\":"<<(s.comparison_input.Enabled()?"true":"false");
    if(s.comparison_input.Enabled())output<<",\"value\":"<<s.comparison_input.Value();
    output<<'}';
    if(include_trace){
        output<<",\"trace\":[";
        for(std::size_t i=0;i<s.size;++i){
            if(i)output<<',';const auto& e=s.trace[(s.next+s.trace.size()-s.size+i)%s.trace.size()];
            output<<"{\"seed\":"<<(e.seed?"true":"false")<<",\"site\":"<<static_cast<unsigned>(e.site)
                <<",\"before\":"<<e.before<<",\"after\":"<<e.after<<",\"value\":"<<e.value<<",\"raw_value\":"<<e.raw_value
                <<",\"draw\":"<<e.draw<<",\"seed_generation\":"<<e.seeds<<'}';
        }
        output<<']';
    }
    output<<'}';if(!output)throw std::runtime_error("cannot write gameplay CRT random report");
}
}
