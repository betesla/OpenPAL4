#include "core/base/diagnostic_snapshots.h"
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace pal4::portable;
void Check(bool value){if(!value)throw std::runtime_error("diagnostic snapshot contract");}
int main(){try{
    DiagnosticSnapshots store;
    Check(JsonText("a\n\"b")=="\"a\\u000a\\\"b\"");
    Check(store.Request("DIAG ERROR").find("false")!=std::string::npos);
    Check(store.Publish("status",std::string(12000,'x')));
    Check(store.Request("DIAG OPEN status").find("\"id\":1")!=std::string::npos);
    Check(store.Publish("status","replacement"));
    const auto old=store.Request("DIAG READ 1 2048");
    Check(old.size()<4096 && old.find("\"next\":4096")!=std::string::npos && old.find("eHh4")!=std::string::npos);
    Check(store.Request("DIAG READ 1 12001").find("error")!=std::string::npos);
    for(unsigned i=0;i<5;++i){store.Publish("error","{\"message\":\"test\"}");store.Request("DIAG ERROR");}
    Check(store.Request("DIAG READ 1 0").find("expired")!=std::string::npos);
    // A channel's latest value can be older than the four most recently opened
    // generations. Opening it must pin it again, not immediately evict itself.
    Check(store.Request("DIAG OPEN status").find("\"id\":2")!=std::string::npos);
    Check(store.Request("DIAG READ 2 0").find("error")==std::string::npos);
    Check(!store.Publish("unbounded-channel","x"));
    // Android must be able to observe controls while its simulation is held;
    // accepting a command without publishing these channels hides failures.
    DiagnosticSnapshots controls;
    for(const auto* name:{"debug_playback","debug_receipt","debug_frame","debug_rejected","debug_live"}){
        Check(controls.Publish(name,"{\"ok\":false}"));
        Check(controls.Request(std::string("DIAG OPEN ")+name).find("\"available\":true")!=std::string::npos);
    }
    Check(controls.Request("DIAG READ 2 0").find("eyJvayI6ZmFsc2V9")!=std::string::npos);
    Check(controls.Publish("actor_pose","{\"schema\":1,\"pose\":{}}"));
    Check(controls.Request("DIAG OPEN actor_pose").find("\"available\":true")!=std::string::npos);
    Check(controls.Publish("save_load","{\"page\":9,\"rows\":[{\"slot\":90,\"header_readable\":true}]}"));
    Check(controls.Request("DIAG OPEN save_load").find("\"available\":true")!=std::string::npos);
    std::thread publisher([&]{for(unsigned i=0;i<100;++i)store.Publish("status",std::to_string(i));});
    for(unsigned i=0;i<100;++i)Check(store.Request("DIAG META").find("channels")!=std::string::npos);
    publisher.join();std::cout<<"pinned diagnostic generations, bounded pages, JSON escaping and concurrent publication passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
