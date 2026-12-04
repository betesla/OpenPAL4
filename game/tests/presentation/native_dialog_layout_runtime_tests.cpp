#include "ui/game/native_dialog_layout_runtime.h"
#include "core/objects/native_base_object_memory.h"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
namespace {
void Check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
class Storage final:public pal4::IStringBufferStorageRuntime {
public:
    pal4::NativeBaseObjectMemory memory;unsigned calls{},fail_at{};
    std::uint32_t Allocate(std::uint32_t n)override{if(++calls==fail_at)throw std::bad_alloc{};return memory.Allocate(n);}
    std::uint32_t Free(std::uint32_t a)override{return memory.Free(a);}
    std::uint32_t ReadDword(std::uint32_t a)override{return memory.ReadDword(a);}
    void WriteDword(std::uint32_t a,std::uint32_t v)override{memory.WriteDword(a,v);}
    void WriteByte(std::uint32_t a,std::uint8_t v)override{memory.WriteByte(a,v);}
};
}
int main()try{
    bool success{};unsigned rejected{};
    for(unsigned failure=1;failure<24;++failure){
        Storage m;m.fail_at=failure;std::array<std::uint32_t,10> frame{};
        const auto object=reinterpret_cast<std::uint32_t>(frame.data());
        unsigned begin{},end{},loads{},prepared{},released{};bool active{};
        pal4::NativeDialogLayoutServices services;
        services.begin_scripts=[&]{Check(!active,"package scope starts once");active=true;++begin;};
        services.end_scripts=[&]{Check(active,"package scope closes once");active=false;++end;};
        services.prepare_path=[&](std::string_view name){Check(active && name=="PropertyWindow" && frame[2] && !frame[6],"actual DLL path prepares between name and prefix allocations");++prepared;};
        services.release_path=[&]{Check(!active,"DLL path releases after package cleanup");++released;};
        services.to_utf8=[&](std::string_view text){Check(active && text=="PropertyWindow/","conversion consumes actual populated prefix");return std::string(text);};
        services.load_layout=[&](auto path,auto prefix,auto group){++loads;
            Check(active && path=="gamedata\\ui\\layouts\\PropertyWindow.xml" && prefix=="PropertyWindow/" && group.empty(),"DLL receives original path/prefix/group inside package scope");
            Check(std::string_view(reinterpret_cast<const char*>(frame[2]),frame[3])=="PropertyWindow" && frame[4]==31u &&
                std::string_view(reinterpret_cast<const char*>(frame[6]),frame[7])==prefix && frame[8]==31u,
                "consumer observes actual retained game string fields with original capacities");return 0x1234u;};
        pal4::NativeDialogLayoutRuntime runtime(m,std::move(services));
        try{Check(runtime.Load(object,"PropertyWindow")==object,"layout returns same caller-owned frame");success=true;}
        catch(const std::bad_alloc&){++rejected;Check(!frame[2] && !frame[6],"allocation failure rolls back both retained fields");}
        Check(!active && begin==end && prepared==released,"all allocation-fault paths restore package scope and actual DLL path");
        if(success){
            Check(loads==1u && frame[9]==0x1234u,"loaded DLL root is published exactly once");
            bool duplicate{};try{runtime.Load(object,"PropertyWindow");}catch(const std::invalid_argument&){duplicate=true;}
            Check(duplicate && loads==1u,"duplicate load cannot replace an owned root");
        }
        runtime.ReleaseFields(object);runtime.ReleaseFields(object);
        Check(!frame[2] && !frame[3] && !frame[4] && !frame[6] && !frame[7] && !frame[8] &&
              m.memory.OutstandingAllocations()==0,"field release is idempotent and frees actual allocations");
        if(success)break;
    }
    Check(success && rejected==2u,"bounded sweep fails each prior native allocation and then succeeds");
    for(unsigned stage=0;stage<5;++stage){
        Storage m;std::array<std::uint32_t,10> frame{};const auto object=reinterpret_cast<std::uint32_t>(frame.data());
        unsigned begin{},end{},paths{},releases{};pal4::NativeDialogLayoutServices services;
        services.begin_scripts=[&]{++begin;if(stage==0)throw std::runtime_error("begin failure");};
        services.end_scripts=[&]{++end;if(stage==2)throw std::runtime_error("secondary cleanup failure");};
        services.to_utf8=[&](std::string_view s){if(stage==1)throw std::runtime_error("convert failure");return std::string(s);};
        services.load_layout=[&](auto,auto,auto)->std::uint32_t{if(stage==4)return 0x1234u;throw std::runtime_error("load failure");};
        if(stage>=3){services.prepare_path=[&](auto){++paths;if(stage==3)throw std::runtime_error("path preparation failure");};
            services.release_path=[&]{++releases;if(stage==4)throw std::runtime_error("path release failure");};}
        pal4::NativeDialogLayoutRuntime runtime(m,std::move(services));bool failed{};
        try{runtime.Load(object,"PropertyWindow");}catch(const std::runtime_error& e){failed=true;
            if(stage==2)Check(std::strcmp(e.what(),"load failure")==0,"cleanup exception preserves original load failure");}
        Check(failed && begin==1u && end==(stage?1u:0u) && paths==releases && !frame[2] && !frame[6] && !m.memory.OutstandingAllocations(),
            "begin/conversion/DLL failures leave no native strings or pending package scope");
    }
    {
        Storage m;std::array<std::uint32_t,10> frame{};const auto object=reinterpret_cast<std::uint32_t>(frame.data());
        pal4::NativeDialogLayoutServices services;services.begin_scripts=[]{};services.end_scripts=[]{};
        services.to_utf8=[](std::string_view s){return std::string(s);};
        services.load_layout=[](auto,auto prefix,auto){Check(prefix=="custom/","explicit retained prefix reaches loader");return 0x5678u;};
        pal4::NativeDialogLayoutRuntime runtime(m,std::move(services));
        const std::string prefix="custom/",alias(80,'a');runtime.Load(object,"PropertyWindow",&prefix,&alias);
        Check(runtime.Text(object+4u)==alias && runtime.Text(object+20u)==prefix && frame[9]==0x5678u,"name override applies after DLL root publication");
        runtime.ReleaseFields(object);Check(!m.memory.OutstandingAllocations(),"grown alias and explicit prefix reclaim fully");
    }
    std::cout<<"PASS: native dialog names/prefix consumers, allocation rollback, scope restoration, exception preservation and teardown\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
