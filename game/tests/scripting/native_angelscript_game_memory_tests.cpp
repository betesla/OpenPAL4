#include <angelscript.h>
#include "as_bstr_util.h"
#include "core/session/native_game_allocator.h"
#include "diagnostics/comparison_game_heap_trace.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <new>
#include <stdexcept>
#include <vector>

extern "C" int pal4_game_heap_trace_enabled();
namespace {
asBSTR late_string{};
void FinalBalance() {
    if(pal4_game_accounted_bytes()!=0u){
        std::fputs("FAIL: SDK process owners did not release their creating heap\n",stderr);std::_Exit(4);
    }
    std::puts("PASS: SDK global owners and late string fully release the game heap");
}
struct RegisterFinalBalance {RegisterFinalBalance(){std::atexit(FinalBalance);}};
#pragma init_seg(lib)
RegisterFinalBalance final_balance_registration;
void LateFree() {
    // Registered before the observer: model the SDK's process-lifetime owners.
    if(pal4_game_heap_trace_enabled()){
        std::fputs("FAIL: game heap observer remains callable after its destruction\n",stderr);
        std::_Exit(3);
    }
    asBStrFree(late_string);
    std::puts("PASS: late SDK free after observer teardown");
}
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
class Stream final:public asIBinaryStream {
    std::vector<unsigned char> bytes;
    std::size_t position{};
public:
    void Read(void* p,int n)override{
        Check(n>=0 && position+static_cast<std::size_t>(n)<=bytes.size(),"bounded bytecode stream read");
        std::memcpy(p,bytes.data()+position,n);position+=n;
    }
    void Write(void* p,int n)override{
        Check(n>=0,"nonnegative bytecode write");auto* begin=static_cast<unsigned char*>(p);bytes.insert(bytes.end(),begin,begin+n);
    }
};
}
int main(int argc,char** argv){
    try{
        Check(argc==2,"trace artifact path required");
        std::atexit(LateFree);
        auto& trace=pal4::GetComparisonGameHeapTrace();
        Check(trace.Enabled(),"trace enabled before engine allocation");
        const auto baseline=pal4_game_accounted_bytes();
        auto* text=asBStrAlloc(64u);
        Check(text && pal4_game_accounted_bytes()>baseline,"actual library BSTR uses game creating heap");
        Check(asBStrLength(text)==64u && text[64]==0 && pal4_game_usable_size(text-4)>=69u,"actual SDK BSTR prefix/terminator preserved");
        asBStrFree(text);Check(pal4_game_accounted_bytes()==baseline,"actual library BSTR free balances");
        auto* host=::operator new(69u);*static_cast<volatile unsigned char*>(host)=1u;
        Check(pal4_game_accounted_bytes()==baseline,"host new remains independent");::operator delete(host);
        Stream stream;
        auto* compiler=asCreateScriptEngine(ANGELSCRIPT_VERSION);Check(compiler!=nullptr,"create compiler");
        constexpr char script[]="int Answer(){ int n=0; for(int i=1;i<5;++i) n+=i*i; return n; }";
        Check(compiler->AddScriptSection("m","m.cs",script,sizeof(script)-1)>=0 && compiler->Build("m")>=0,"compile actual SDK loop/variables");
        Check(compiler->SaveByteCode("m",&stream)>=0 && compiler->Release()==0,"save bytecode and release compiler");
        auto* engine=asCreateScriptEngine(ANGELSCRIPT_VERSION);Check(engine && engine->LoadByteCode("m",&stream)>=0,"restore through actual SDK library");
        asIScriptContext* context{};Check(engine->CreateContext(&context)>=0 && context,"create restored context");
        Check(context->Prepare(engine->GetFunctionIDByName("m","Answer"))>=0 && context->Execute()==asEXECUTION_FINISHED && context->GetReturnDWord()==30u,"execute restored bytecode");
        Check(context->Release()==0 && engine->Release()==0,"release actual context and engine");
        const auto cleanup=asThreadCleanup();
        Check(cleanup>=0 || cleanup==asERROR,"public SDK thread cleanup or documented single-thread unsupported result");
        Check(asGetActiveContext()==nullptr,"no active script context survives engine release");
        // This SDK's single-thread configuration retains its thread cache until
        // the real SDK global destructor. FinalBalance runs after that owner.
        late_string=asBStrAlloc(37u);Check(late_string!=nullptr,"retain actual SDK string through process shutdown");
        std::ofstream out(argv[1]);out<<"{\"retained_game_bytes\":"<<pal4_game_accounted_bytes()<<",\"trace\":";trace.Write(out);out<<'}';out.close();Check(bool(out),"write actual SDK allocation trace");
        std::cout<<"PASS: actual AS2.2 BSTR, compile/save/load/execute, creating-domain balance and independent host new\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';std::_Exit(1);}
}
