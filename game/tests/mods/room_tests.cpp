// Explicit loopback only: no LAN discovery, external service, game or invitation log.
#include "app/mods/room_wire.h"
#include "core/mods/room_file.h"
#include <array>
#include <chrono>
#include <iostream>
#include <thread>
#include <stdexcept>

using namespace pal4::mods::room;
using namespace std::chrono_literals;
void check(bool okay){if(!okay)throw std::runtime_error("room assertion failed");}
int main(int argc,char** argv){
    const bool via=argc==2 && std::string_view(argv[1])=="--relay";
    check(argc==1 || via);
    check(relayAddress("127.0.0.1") && relayAddress("10.0.2.2") && relayAddress("203.0.113.7"));
    check(!localAddress("203.0.113.7"));
    for(const char* s:{"", "0.0.0.0","169.254.1.1","224.0.0.1","127.0.0.2","192.168.1.255","bad","127.0.0.1:80"})
        check(!relayAddress(s));
    check(normalize("abcd-efgh-jklm-npqr-stuv")=="ABCDEFGHJKLMNPQRSTUV");
    check(normalize("01").empty() && !localAddress("localhost") && !localAddress("127.0.0.255"));
    check(localAddress("127.0.0.1") && localAddress("10.0.2.2"));
    auto valid=[](const std::string& s){return s=="云天河" || s=="guest";};
    auto now=[](){return Tick(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());};
    J p={{"scene","M01_1"},{"x",.25},{"y",-3},{"z",6},{"actor",3},{"action",6},{"yaw",1.2}};
    check(validPose(p));auto q=p;q["x"]=1e6;check(!validPose(q));
    q=p;q["action"]=7;check(!validPose(q));q=p;q["extra"]=1;check(!validPose(q));
    Options o{"test.room/0.4.0/4","127.0.0.1",false,47462};
    Wire host;std::array<Wire,8> clients;
    try{host.hostVia(o,2,now(),"127.0.0.1");check(false);}catch(const std::runtime_error&){check(!host.active());}
    o.lan=via;
    auto create=[&](int n){
        if(via)host.hostVia(o,n,now(),"127.0.0.1");
        else host.host(o,n,now());
    };
    auto join=[&](Wire& w,const Options& opt,std::string invite){
        if(via)w.joinVia(opt,invite,now(),"127.0.0.1");
        else w.join(opt,invite,now());
    };
    try{host.host(o,9,now());check(false);}catch(const std::runtime_error&){check(!host.active());}
    create(8);
    auto code=host.code();check(code.size()==20 && normalize(code)==code);
    auto spin=[&](auto done,int expectedFailure=-1){
        auto until=now()+8000;
        while(now()<until){
            host.step(now(),p,valid);
            for(int i=0;i<8;i++)if(clients[i].active()){
                try{clients[i].step(now(),q,valid);}
                catch(const std::exception& e){
                    check(i==expectedFailure);
                    if(i==7)check(std::string(e.what())=="room.full");
                    clients[i].stop();
                }
            }
            if(done())return;
            std::this_thread::sleep_for(2ms);
        }
        throw std::runtime_error("room loopback timeout");
    };
    q=p;
    auto old=o;old.edition="test.room/0.3.1/3";
    join(clients[0],old,code);spin([&]{return !clients[0].active();},0);
    auto wrong=code;wrong.front()=code.front()=='A'?'B':'A';
    join(clients[0],o,wrong);spin([&]{return !clients[0].active();},0);
    for(int i=0;i<7;i++)join(clients[i],o,code);
    spin([&]{
        if(host.peers().size()!=7)return false;
        for(int i=0;i<7;i++)if(clients[i].peers().size()!=7)return false;
        return true;
    });
    join(clients[7],o,code);spin([&]{return !clients[7].active();},7);
    check(clients[0].send(now(),"云天河",valid));
    bool atHost=false,atPeer=false;
    spin([&]{
        for(auto& m:host.drain())atHost|=m.text=="云天河" && m.id==clients[0].self();
        for(auto& m:clients[6].drain())atPeer|=m.text=="云天河" && m.id==clients[0].self();
        return atHost && atPeer;
    });
    check(!host.send(now(),"bad",valid));
    for(int i=0;i<4;i++)check(host.send(now(),"guest",valid));
    check(!host.send(now(),"guest",valid));
    q["scene"]="Q01_2";spin([&]{return host.peers().at(0).at("scene")=="Q01_2";});
    q=nullptr;spin([&]{return host.peers().at(0).at("scene")=="";});
    clients[0].stop();spin([&]{return host.peers().size()==6;});
    join(clients[7],o,code);spin([&]{return clients[7].peers().size()==7;});
    host.stop();
    for(auto& c:clients)if(c.active()){
        bool disconnected=false;
        for(int i=0;i<200 && !disconnected;i++){
            try{c.step(now(),p,valid);}catch(const std::exception&){disconnected=true;}
            std::this_thread::sleep_for(1ms);
        }
        check(disconnected);c.stop();
    }
    create(2);check(host.code()!=code);
    if(via)std::cout<<"paired through self-hosted standby streams: ";
    std::cout<<"private room loopback: version, invite, 2-8, capacity, chat, scene, departure passed\n";
}
