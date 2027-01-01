#include "app/mods/dev_provider.h"
#include "app/mods/mod_runtime.h"
#include "core/effects/uv_animation.h"
#include <rw.h>
#include <nlohmann/json.hpp>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using namespace pal4::portable;
using Bytes=std::vector<std::uint8_t>;
using Json=nlohmann::json;

void check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
void near(float actual,float expected){check(std::abs(actual-expected)<2e-6f,"unexpected UV transform or clock");}
void word(Bytes& b,std::uint32_t v){
    for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));
}
void scalar(Bytes& b,float v){word(b,std::bit_cast<std::uint32_t>(v));}
void chunk(Bytes& out,unsigned id,const Bytes& payload){
    word(out,id);word(out,static_cast<std::uint32_t>(payload.size()));word(out,0x1803ffff);
    out.insert(out.end(),payload.begin(),payload.end());
}
Bytes asset(){
    Bytes count,body,bytes;
    word(count,2);chunk(body,1,count);
    for(unsigned channel=0;channel<2;++channel){
        Bytes a;
        word(a,0x100);word(a,0x1c1);word(a,2);word(a,0);scalar(a,100);word(a,0);
        a.resize(56);a[24]=channel?'R':'T';
        for(unsigned i=0;i<8;++i)word(a,channel);
        for(unsigned i=0;i<2;++i){
            scalar(a,i?100.f:0.f);
            for(float f:{0.f,1.f,1.f,0.f,i?-1.f:0.f,0.f})scalar(a,f);
            word(a,i?0:0xff90a204);
        }
        chunk(body,0x1b,a);
    }
    chunk(bytes,0x2b,body);return bytes;
}
Json stats(){
    return Json::parse(pal4::mods::DevRequest(R"({"op":"rules.stats"})")).at("pal4.rules.animation");
}

void run(const std::filesystem::path& root,bool changed){
#ifdef _WIN32
    check(!_wputenv_s(L"PAL4_MOD_ROOT",root.c_str()),"set root");
#else
    check(!setenv("PAL4_MOD_ROOT",root.c_str(),1),"set root");
#endif
    auto lease=pal4::mods::AcquireModRuntime();
    check(bool(lease),"missing signed chapter lease");
    const auto status=Json::parse(pal4::mods::DevRequest(R"({"op":"status"})"));
    check(status.at("lock").at("providers").at("pal4.rules.animation")==
          Json::array({changed?"test.animation":"pal4.base"}),"unexpected animation provider");
    std::weak_ptr<const Bytes> source;
    std::unique_ptr<UvAnimationPlayback> live;
    int baseline{};
    {
        auto bytes=std::make_shared<const Bytes>(asset());source=bytes;
        UvAnimationDictionary dictionary(bytes);
        baseline=::rw::Material::numAllocated;
        std::array<UvAnimationSlots,5> slots{};
        slots[0][0]=slots[1][0]=slots[3][0]="T";slots[2][0]="t";
        auto invalid=slots;invalid[3][0]="missing";
        bool rejected=false;
        try{(void)dictionary.Bind(invalid);}catch(const std::exception&){rejected=true;}
        check(rejected && ::rw::Material::numAllocated==baseline,"invalid binding allocated an object");
        live=dictionary.Bind(slots);
    }
    check(!source.expired(),"playback lost its dictionary");
    const int active=baseline+(changed?3:4);
    check(::rw::Material::numAllocated==active,"wrong real material allocation count");
    {
        const auto start=live->Capture();
        check(start.materials[0].slots[0]==(changed?"R":"T") && start.materials[1].slots[0]==(changed?"":"T") &&
              start.materials[2].slots[0]=="t","material policy selection mismatch");
        near(start.materials[0].times[0],changed?25.f:0.f);
        near(start.materials[0].matrices[1][4],changed?-.25f:0.f);
        for(unsigned i=0;i<5;++i){live->Advance(i,5.f);live->Apply(i);}
        const auto applied=live->Capture();
        near(applied.materials[0].times[0],changed?40.f:5.f);
        near(live->Matrices(0)[0][4],changed?0.f:-.05f);
        near(live->Matrices(0)[1][4],changed?-.4f:0.f);
        near(live->Matrices(1)[0][4],changed?0.f:-.05f);
        near(live->Matrices(2)[0][4],-.05f);
        near(live->Matrices(3)[0][4],-.05f);
        check(live->Matrices(4)[0]==kIdentityUv,"empty material acquired a clock");
        const auto count=stats();
        check(count.at("uvBind").at("calls")==4 && count.at("uvBind").at("accepted")== (changed?3:4) &&
              count.at("uvPlay").at("calls")== (changed?3:4) && count.at("uvPlay").at("accepted")== (changed?2:4),
              "factory decisions were not independently validated");
        if(changed)check(count.at("uvAdvance").at("accepted")==2,"dynamic policy not called");
        else check(!count.contains("uvAdvance"),"identity policy needs no per-frame VM");
        live->Restore(start);
        check(live->Capture()==start && stats()==count && ::rw::Material::numAllocated==active,
              "checkpoint replayed policy or leaked a material");
        auto corrupt=start;corrupt.materials[0].times[0]=-1;
        bool rejected=false;
        try{live->Restore(corrupt);}catch(const std::exception&){rejected=true;}
        check(rejected && live->Capture()==start && ::rw::Material::numAllocated==active,
              "failed candidate disturbed live playback");
        std::cout<<count.dump()<<'\n';
    }
    live.reset();
    check(source.expired() && ::rw::Material::numAllocated==baseline,"engine did not release playback");
}
} // namespace

int main(int argc,char** argv){
    try{
        check(argc==2,"usage: pal4_mod_p3_animation <fixture>");
        const auto root=std::filesystem::absolute(argv[1]);
        run(root/"official",false);
        run(root/"override",true);
        run(root/"official",false);
        std::cout<<"PASS signed UV factory: clip remap, disable, phase, dynamic time, budgets, rollback and release\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
