#include "app/sdl/buffered_player_diagnostics.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
namespace fs=std::filesystem;
using namespace pal4::portable;
void Check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
struct Directory {
    fs::path path=fs::temp_directory_path()/("pal4-probes-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    Directory(){Check(fs::create_directory(path),"temporary directory collision");}
    ~Directory(){std::error_code ec;fs::remove_all(path,ec);}
    std::string Read(const char* name) const {
        std::ifstream input(path/name);
        Check(bool(input),"expected exported file");
        return std::string(std::istreambuf_iterator<char>(input),{});
    }
};
void Lifecycle(){
    Directory dir;
    const auto base=dir.path.string();
    SessionProbeFiles snapshots;
    std::ostringstream trace;
    const auto write=[&](const char* name,const char* value){
        snapshots.Record(base,name,[&](std::ostream& out){out<<value;});
    };
    {
        BufferedPlayerDiagnostics live(snapshots,base,trace,false);
        write("live.json","{}");
        Check(dir.Read("live.json")=="{}","live diagnostic must be immediate");
    }
    int calls=0;
    try{
        BufferedPlayerDiagnostics buffer(snapshots,base,trace,true);
        Check(snapshots.Deferred(),"buffer did not activate");
        for(int i=0;i<12;++i){
            snapshots.Record(base,"player.json",[&](std::ostream& out){
                ++calls;out<<"{\"index\":"<<i<<"}";
            });
        }
        write("other.json","{\"saved\":true}");
        write("reset.json","1");
        snapshots.Forget("reset.json");
        trace<<"game call\n"<<std::flush<<"second"<<std::endl;
        Check(calls==12 && trace.str().empty() && !fs::exists(dir.path/"player.json"),
              "deferred I/O must not defer observation or flush per command");
        throw 42;
    }catch(int code){Check(code==42,"changed error");}
    Check(!snapshots.Deferred() && !fs::exists(dir.path/"reset.json"),"reset resurrected stale diagnostics");
    Check(dir.Read("player.json")=="{\"index\":11}" && dir.Read("other.json")=="{\"saved\":true}",
          "latest per-file content on unwind");
    trace<<"tail";
    Check(trace.str().starts_with("game call\nsecond\nsession diagnostics snapshots=14 files=2 skipped=0") &&
          trace.str().ends_with("tail"),"trace not restored or diagnostics lost");
}
void Capacity(){
    Directory dir;
    const auto base=dir.path.string();
    SessionProbeFiles snapshots;
    Check(snapshots.Defer(),"defer");
    constexpr auto limit=SessionProbeFiles::maxFileBytes;
    const std::string big(limit,'x');
    auto fill=[&](const char* name,std::size_t size){
        snapshots.Record(base,name,[&](std::ostream& out){
            out.write(big.data(),std::streamsize(size));
            if(!size)out<<big<<big<<'!';
            Check(out.good(),"too-large diagnostics must not fail the game");
        });
    };
    fill("huge.json",13);fill("huge.json",0);
    fill("a",limit);fill("b",limit);fill("c",limit);fill("d",limit);fill("full",8);
    snapshots.Forget("a");fill("again",9);
    const auto stats=snapshots.Export(base);
    Check(!fs::exists(dir.path/"huge.json") && !fs::exists(dir.path/"full"),"partial or stale output");
    Check(stats.skipped==2 && stats.peak==SessionProbeFiles::maxSavedBytes &&
          stats.saved==4 && stats.failed==0 && dir.Read("b")==big && dir.Read("again").size()==9,
          "snapshot caps or reuse");
    Check(snapshots.Export(base).saved==0,"duplicate export");
    snapshots.Defer();fill("unwritable",10);
    Check(snapshots.Export(base+"/missing").failed==1,"export error not counted");
}
void FullBlocks(){
    Directory dir;
    const auto base=dir.path.string();
    const auto path=dir.path/"runtime.log";
    SessionProbeFiles snapshots;
    std::ofstream trace(path);
    std::string message(2*BufferedPlayerDiagnostics::logBytes+17,'z');
    for(std::size_t i=0;i<message.size();++i)message[i]=char('a'+i%26);
    {
        BufferedPlayerDiagnostics buffer(snapshots,base,trace,true);
        trace.write(message.data(),std::streamsize(message.size()));
    }
    trace<<"after";trace.close();
    const auto bytes=dir.Read("runtime.log");
    Check(bytes.starts_with(message+"session diagnostics") && bytes.ends_with("after") &&
          bytes.find("full_log_blocks=2")!=bytes.npos,"log block boundary");
}
} // namespace
int main(){
    try{Lifecycle();Capacity();FullBlocks();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"PASS bounded session snapshots, ordered log blocks and unwind export\n";
}
