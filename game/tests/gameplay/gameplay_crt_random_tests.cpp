#include "core/session/gameplay_crt_random.h"
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
template<class F>void Reject(F action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}Check(rejected,"invalid comparison input was accepted");}
}
int main(){try{
    unsigned time=1234;GameplayCrtRandom random([&]{return time++;});
    constexpr std::array values{41,18467,6334,26500,19169,15724,11478,29358,26962,24464};
    for(const int expected:values)Check(random.Next15(CrtRandomSite::monster)==expected,"original seed1 sequence");
    Check(random.Snapshot().draws==10 && random.Snapshot().seeds==0,"original default state without implicit seed");
    random.Seed(0,CrtRandomSite::game);Check(random.Next15()==38,"zero seed is not substituted with1");
    GameplayCrtRandom reference;reference.Seed(1234,CrtRandomSite::game);
    ParticleRandom& particles=random;particles.Seed(particles.Time());
    Check(random.Snapshot().seed==1234 && random.Snapshot().time_reads==1,"particle time seed uses actual supplied clock");
    for(unsigned i=0;i<10000;++i)Check(random.Next15(i%2?CrtRandomSite::particle:CrtRandomSite::monster)==reference.Next15(),"particles and monsters consume one shared stream");
    Check(random.Time()==1235,"time provider is not a constant preview clock");
    random.SetTracing(true);random.Seed(0xffffffffu,CrtRandomSite::monster);
    for(unsigned i=0;i<200;++i)(void)random.Next15(CrtRandomSite::monster);
    const auto before=random.Snapshot();std::ostringstream report;random.WriteReport(report,true);
    const auto after=random.Snapshot();
    Check(before.state==after.state && before.draws==after.draws && before.seeds==after.seeds && before.time_reads==after.time_reads,"report consumes no RNG/time");
    const auto text=report.str();std::size_t events=0,offset=0;
    while((offset=text.find("\"before\":",offset))!=std::string::npos){++events;++offset;}
    Check(events==128 && text.find("\"site\":1")!=std::string::npos,"bounded trace retains original consumer identity");
    random.SetTracing(false);random.Seed(1,CrtRandomSite::game);
    Check(random.Next15()==41 && random.Snapshot().draws_since_seed==1,"reseed restores sequence and counter");
    GameplayCrtRandom controlled,raw;
    Reject([&]{controlled.ConfigureComparisonInput(16384,true);});
    controlled.SetTracing(true);
    Reject([&]{controlled.ConfigureComparisonInput(16384,false);});
    Reject([&]{controlled.ConfigureComparisonInput(32768,true);});
    Check(!controlled.ComparisonInputValue(),"rejected setup changed controlled input");
    controlled.ConfigureComparisonInput(16384,true);
    Check(controlled.ComparisonInputValue()==16384 && controlled.Snapshot().draws==0 && controlled.Snapshot().seeds==0,"configuration consumes no raw samples");
    Reject([&]{controlled.ConfigureComparisonInput(16384,true);});
    Reject([&]{controlled.SetTracing(false);});
    Check(controlled.Next15()==16384 && raw.Next15()==41,"controlled input and original golden sample were not separated");
    std::ostringstream first_controlled_trace;controlled.WriteReport(first_controlled_trace,true);
    Check(first_controlled_trace.str().find("\"value\":16384,\"raw_value\":41")!=std::string::npos,"trace hid the real raw sample behind the consumer input");
    for(const auto seed:{1u,0u,0xffffffffu}){
        controlled.Seed(seed,CrtRandomSite::game);raw.Seed(seed,CrtRandomSite::game);
        for(unsigned i=0;i<256;++i){
            const auto site=static_cast<CrtRandomSite>(i%3);
            Check(controlled.Next15(site)==16384,"controlled input did not reach actual consumer return");
            (void)raw.Next15(site);
            Check(controlled.Snapshot().state==raw.Snapshot().state && controlled.Snapshot().draws==raw.Snapshot().draws,"controlled input changed the raw engine transition/count");
        }
    }
    std::ostringstream controlled_report;controlled.WriteReport(controlled_report,true);
    Check(controlled_report.str().find("\"comparison_input\":{\"enabled\":true,\"value\":16384}")!=std::string::npos &&
          controlled_report.str().find("\"raw_value\":")!=std::string::npos,"controlled and raw observations are not explicit");
    for(unsigned mode=0;mode<3;++mode){
        GameplayCrtRandom used([]{return 123u;});used.SetTracing(true);
        if(mode==0)(void)used.Time();else if(mode==1)used.Seed(1);else(void)used.Next15();
        const auto before_setup=used.Snapshot();Reject([&]{used.ConfigureComparisonInput(16384,true);});
        Check(!used.ComparisonInputValue() && used.Snapshot().state==before_setup.state && used.Snapshot().time_reads==before_setup.time_reads,"late setup changed active owner");
    }
    for(unsigned value:{0u,32767u}){GameplayCrtRandom edge;edge.SetTracing(true);edge.ConfigureComparisonInput(value,true);Check(edge.Next15()==static_cast<int>(value),"valid boundary controlled input rejected");}
    std::cout<<"original CRT15 golden/zero/reseed, shared consumer stream, clock injection and bounded observational trace passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
