#include "app/sdl/mod_recorder.h"
#include "app/sdl/recorder_codec.h"
#include "app/sdl/recorder_budget.h"
#include <array>
#include <stdexcept>
#include <thread>

using namespace pal4::sdl_game::recording;
void expect(bool ok){if(!ok)throw std::runtime_error("recorder contract");}

struct Stub final: Endpoint {
    unsigned requests{};
    bool request(std::string_view,std::string_view) override {++requests;return true;}
    State status(std::string_view)const override{return {"idle",{},{}};}
};
int main(){
    expect(!Request("owner","start")&&Status("owner").phase=="unavailable");
    Stub stub;
    endpoint=&stub;
    expect(!Request("","start")&&!Request("owner","file")&&!Request("owner","../x.mp4"));
    expect(!Request(std::string(129,'z'),"stop"));
    expect(Request("demo","start")&&Request("demo","start-clean")&&Request("demo","stop")&&stub.requests==3);
    bool other{};
    std::thread t([&]{other=Request("demo","start");});t.join();
    expect(!other);
    endpoint=nullptr;
    expect(SamplingRate(false)==24 && SamplingRate(true)==30);
    const auto reserve=FinalizationReserve(123456u);
    expect(reserve==128ull*1024ull*1024ull+123456ull*64ull);
    expect(!HasRecordingReserve(reserve-1,123456u) && HasRecordingReserve(reserve,123456u));
    expect(FinalizationReserve(UINT64_MAX)==UINTMAX_MAX && !HasRecordingReserve(UINTMAX_MAX,UINT64_MAX));
    Frame f{};
    for(int y=0;y<2;++y)for(int x=0;x<4;++x){
        const auto red=std::uint8_t(x<2?255:0);
        f.rgba.insert(f.rgba.end(),{red,0,0,255});
    }
    std::array<std::uint8_t,12> out{};
    Yuv(f,4,2,out.data(),out.size());
    expect(out==std::array<std::uint8_t,12>{82,82,16,16,82,82,16,16,90,240,128,128});
    Yuv(f,4,2,out.data(),out.size(),true);
    expect(out==std::array<std::uint8_t,12>{82,82,16,16,82,82,16,16,90,128,240,128});
    bool shortBuffer=false;
    try {Yuv(f,4,2,out.data(),out.size()-1);}catch(const std::runtime_error&){shortBuffer=true;}
    expect(shortBuffer);
}
