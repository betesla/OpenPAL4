#include "app/mods/dev_provider.h"
#include "app/mods/dev_commit.h"
#include "app/mods/p0_bridge.h"
#include "core/combat/physical_provider.h"
#include "core/combat/start_attack_task.h"
#include "core/mods/engine_hooks.h"
#include "core/mods/ui_system.h"
#include "core/resources/package.h"
#include "p1_probe.h"
#include "frame_checks.h"
#include "object_probe.h"
#include "p2_services.h"
#include "p2_codec.h"
#include "semantic_frame_checks.h"
#include <algorithm>
#include <chrono>
#include <nlohmann/json.hpp>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <thread>

namespace pal4::mods { void CheckRuleVectors(bool); }
namespace {
using namespace pal4;
using namespace pal4::mods;
using Json=nlohmann::json;

void check(bool ok,const char* reason) {
    if(!ok)throw std::runtime_error(reason);
}
void generation_contract() {
    check(PublishesGeneration({{"op","apply"}}, R"({"active":true})"), "desktop commit skipped");
    for (const auto* name : {"code.apply", "post.apply"}) {
        const Json request = {{"op",name}};
        check(PublishesGeneration(request, R"({"applied":true,"generation":2})"), "preview commit skipped");
        for (auto reply : {"{}", "not JSON", R"({"applied":false})", R"({"applied":1})",
                           R"({"applied":true,"error":{"code":"generation.stale"}})"})
            check(!PublishesGeneration(request, reply), "invalid preview published");
    }
    for (auto name : {"reload.plan", "code.plan", "post.plan", "code.status", "post.status", "service.json"})
        check(!PublishesGeneration({{"op",name}}, R"({"active":true,"applied":true})"), "non-commit published");
}
void root(const std::filesystem::path& path) {
#ifdef _WIN32
    check(!_wputenv_s(L"PAL4_MOD_ROOT",path.c_str()),"set root");
#else
    check(!setenv("PAL4_MOD_ROOT",path.c_str(),1),"set root");
#endif
}
void ui_contract() {
    ui::System system;
    std::map<std::string,std::pair<std::string,std::string>> declarations;
    for(const auto& [key,file]:SelectedContent("ui/panels/"))
        declarations[key]={file.package,file.text};
    system.Load(declarations);
    system.SetVisible(true);
    int hits=0;
    const ui::Action fire=[&](auto owner,auto method,int value){
        check(InvokeUiAction(owner,method,value)==11,"action must pass through hook and owner handler");
        ++hits;
    };
    check(system.Pointer(30,40,true,false,fire) && system.Pointer(30,40,false,true,fire),"pointer");
    for(const auto* key:{"key:F6","pad:X"})
        check(system.Shortcut(key,true,false,fire) && system.Shortcut(key,false,true,fire),"binding");
    system.Activate(true,false,fire);
    system.Cancel();
    system.Activate(false,true,fire);
    check(hits==3 && !InvokeUiAction("probe.first","half",1),"cancel or private action leaked");
}
}
int main(int argc,char** argv) try {
    generation_contract();
    if(argc==3 && std::string_view(argv[1])=="--rules"){
        root(std::filesystem::absolute(argv[2]));
        auto host=AcquirePhysicalProvider();
        const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
        const bool changed=status.at("lock").at("hooks").contains("@service/pal4.rules.damage::magicDamage(json)->json");
        const std::string subtract="@engine/native::02ef6074c41bc488.frame(i32)->i32";
        if(status.at("lock").at("hooks").contains(subtract)){
            std::array<float,3> dst{7,8,9},operand{3,2,1};
            check(ScriptVector3Operations::Subtract(dst,operand)==&operand,"wrong native reference identity");
            const auto proof=Json::parse(DevRequest(R"({"op":"status"})"));
            check(!proof.at("engineFailures").contains(subtract),"invalid native loan");
            check(proof.at("engineHits").at(subtract).at("original")==!changed,"original not intercepted");
            check(dst==(changed ? std::array<float,3>{7,8,9} : std::array<float,3>{4,6,8}),
                  "wrong original side effect");
            std::cout<<"PASS reference identity and original side effects; replacement="<<changed<<std::endl;
        }
        CheckRuleVectors(changed);
        const auto stats=Json::parse(DevRequest(R"({"op":"rules.stats"})"));
        std::cout<<stats.dump()<<std::endl;
        for(const auto method:{"elementStep","skillDamage","magicDamage","extendedDamage"}){
            const auto& count=stats.at("pal4.rules.damage").at(method);
            check(count.at("accepted")==(std::string_view(method)=="elementStep"?1280:256) &&
                  count.at("accepted")==count.at("calls"),"signed rule did not execute");
        }
        std::cout<<"PASS signed decisions: 768 pairs, 1280 elemental steps, exact bits, writeback, RNG and reads; override="<<changed<<std::endl;
        return 0;
    }
    check(argc==2,"p0_probe FIXTURE");
    frame_checks::run();
    p2codec::run();
    semantic_frame_checks::run();
    const auto dir=std::filesystem::absolute(argv[1]);
    root(dir/"active");
    auto host=AcquirePhysicalProvider();
    auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    std::cout<<"lock="<<status.at("lockSha256")<<'\n';
    check(EngineInt(EnginePoint::MoveSpeed,100)==202,"mixed TS / wasm composition");
    check(EngineMilli<EnginePoint::WaitMs>(0.5)==0.25,"selected replacement");
    ui_contract();
    const bool p1=status.at("lock").at("resources").contains("party/demo");
    const bool p2=status.at("lock").at("providers").contains("probe.batch");
    if(p1)p1probe::run();
#ifdef PAL4_TEST_SDL_EVENTS
    extern void test_sdl_inputs();
    test_sdl_inputs();
    std::cout<<"PASS SDL events (touch, mouse, keyboard, controller), overlay batch, cancellation\n";
#endif

    // Empty, valid CPK. None of the following bytes exists in this backing archive.
    std::string header(128,0);
    header.replace(0,4,"RST\x1a");
    std::istringstream input(header);
    auto package=std::make_unique<portable::PackageReader>(input);
    const std::vector<std::uint8_t> expected{0,255,65};
    check(package->Read("DATA\\Check.bin")==expected,"binary member");
    check(package->ReadIfPresent("data/check.bin")==expected,"optional member");
    check(!package->ReadIfPresent("data/absent"),"unrelated member");
    std::ostringstream copy;
    check(package->CopyTo("data/check.bin",copy)==3 && copy.str()==std::string("\0\xff""A",3),"copy");
    portable::PackageMemberStream stream(*package,"data/large.bin",1);
    constexpr auto end=std::uint64_t(9)<<30;
    check(stream.Size()==end+4 && !stream.InMemory(),"64-bit lazy size");
    if(p1)p1probe::seek(stream,status);
    auto benchmark=[&](const char* mode,unsigned n){
        using Clock=std::chrono::steady_clock;
        std::array<double,5> samples{};
        for(auto& sample:samples){
            const auto start=Clock::now();
            for(unsigned i=0;i<n;++i)stream.Seek(1000+i%500);
            sample=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/n;
            check(stream.Position()==1000+(n-1)%500,"benchmark wrong position");
        }
        std::sort(samples.begin(),samples.end());
        std::cout<<"BENCH Seek "<<mode<<" median_ns="<<samples[2]<<" n="<<n<<" repeats=5\n";
    };
    std::array<std::uint8_t,8> data{};
    for(const auto& [key,chain]:status.at("lock").at("hooks").items()){
        if(!key.ends_with(".frame(i32)->i32") || !chain.contains("before"))continue;
        auto evidence=[](){return Json::parse(DevRequest(R"({"op":"status"})"));};
        stream.Seek(91337);
        if(stream.Position()!=91341)throw std::runtime_error("frame composition "+evidence().at("engineFailures").dump());
        check(package->ReadRaw("probe/raw",9007199254740993ull,data)==3,"frame u64 + string + replace");
        check(package->Read("probe/bytes")==std::vector<std::uint8_t>{10,255,3},"typed vector result");
        if(p2){
            const auto selected=package->Find("virtual/p2");
            const auto list=package->ListEntries();
            check(selected && selected->offset==27 && selected->decoded_bytes==8 && selected->codec==1 &&
                list.size()==1 && list[0].name=="virtual/p2" && list[0].hash==52,"optional and vector of records");
            std::cout<<"PASS signed optional<record> and vector<record> in the real CPK reader\n";
            p2services::run();
        }
        const auto trace=evidence();
        for(const auto& [target,phases]:status.at("lock").at("hooks").items()){
            if(!target.ends_with(".frame(i32)->i32"))continue;
            if(!trace.at("engineHits").contains(target) || trace.at("engineFailures").contains(target))
                throw std::runtime_error("missing live frame "+target+" "+trace.at("engineFailures").dump());
        }
        benchmark("signed-mixed",100);
        check(!evidence().at("engineFailures").contains(key),"benchmark hook disabled");
        stream.Seek(91344);
        check(stream.Position()==91344 && evidence().at("engineFailures").contains(key),"expired object handle and fallback");
        std::cout<<"PASS frame TS/Wasm next original replace ctor object fields method vector exact-u64 stale handle fallback\n";
        auto reload=[&](const char* profile,bool reject=false){
            const auto generation=evidence().at("generation").get<std::uint64_t>();
            const auto path=(dir/profile).generic_u8string();
            const Json request={{"op","apply"},{"id",profile},{"expectedGeneration",generation},
                                {"root",std::string(path.begin(),path.end())}};
            const auto receipt=Json::parse(DevRequest(request.dump()));
            if(reject){
                check(receipt.at("error").at("code")=="chapter.restart" && evidence().at("generation")==generation,
                      "unsafe detach must not change generation");
                return;
            }
            if(receipt.contains("error") || receipt.at("generation")!=generation+1)
                throw std::runtime_error("reload rejected: "+receipt.dump().substr(0,300));
        };
        if(p2)probe_objects();
        reload("clean",true);
        reload("ts-only");
        if(p2){probe_objects_detached();p2services::disabled();}
        stream.Seek(91337);
        check(stream.Position()==91337,"hook survived live detach");
        reload("active");
        if(p2)probe_objects_returned();
        portable::PackageMemberStream second(*package,"data/large.bin",1);
        stream.Seek(91337);
        check(stream.Position()==91341 && evidence().at("lockSha256")==status.at("lockSha256"),
              "native hook failed to reattach to a live object");
        std::cout<<"PASS resource detach rejected; live Wasm detach/reattach: same stream 91341->91337->91341\n";
    }
    check(package->ReadRaw("data/large.bin",(1ull<<32)-2,data)==8 && data[7]=='a',"4 GiB seek");
    bool bounded=false;
    try { (void)package->Read("data/large.bin",12); } catch(const std::length_error&) { bounded=true; }
    check(bounded,"bulk read must respect memory limit");
    host.reset();
    benchmark("detached",100000);
    check(!package->ReadIfPresent("data/check.bin"),"detached generation leaked");
    root(dir/"clean");
    auto clean=AcquirePhysicalProvider();
    check(EngineInt(EnginePoint::MoveSpeed,100)==100 && EngineMilli<EnginePoint::WaitMs>(0.5)==0.5,
          "disabled hooks");
    check(SelectedContent("ui/panels/").empty() && !package->ReadIfPresent("data/check.bin"),"disabled data");
    if(p1)p1probe::disabled(stream);
    // A movie reader outlives the session which opened it. It must never switch
    // backing objects mid-read, and a worker must not call back into the VM.
    bool ok=false;
    std::thread decoder([&]{
        try {
            stream.Seek(end-2);
            ok=stream.Read(data)==6 && std::string(data.begin(),data.begin()+6)=="aaend!" &&
               stream.Read(data)==0 && stream.Position()==end+4;
        } catch(...) {}
    });
    decoder.join();
    check(ok,"decoder generation pin or cross-chunk EOF");
    std::cout<<"PASS mixed-hooks replacement panel pointer keyboard controller isolation "
                 "CPK-inline bounded-read seek-4GiB seek-9GiB worker-pin disable\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<"FAIL "<<e.what()<<'\n';return 1; }
