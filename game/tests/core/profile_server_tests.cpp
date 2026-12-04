#include "core/base/frame_profile.h"
#include "core/base/profile_server.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdlib>
#include <iostream>
using namespace pal4::portable::profile;
void Check(bool condition){if(!condition){std::cerr<<"network profile contract failed\n";std::exit(1);}}
int main(int argc,char**){
    Server server(36789);Check(server.Ready());
    if(argc>1){
        for(unsigned f=0;f<240;++f){
            {FrameScope frame;Context("fixture",800,600,0);
                for(unsigned i=0;i<40;++i){Scope event("fixture.draw");Draw(6,i*6,1,2,3,3);}}
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return 0;
    }
    Server conflicting(36789);Check(!conflicting.Ready());
    const int fd=socket(AF_INET,SOCK_DGRAM,0);Check(fd>=0);
    timeval timeout{1,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    sockaddr_in peer{};peer.sin_family=AF_INET;peer.sin_port=htons(36789);peer.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    auto request=[&](std::string_view text){
        Check(sendto(fd,text.data(),text.size(),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer))>0);
        char buffer[16000]{};const auto n=recv(fd,buffer,sizeof(buffer),0);Check(n>0);return std::string(buffer,static_cast<std::size_t>(n));
    };
    {
        FrameScope frame;Scope pending("blocked_main_thread");
        Check(request("STATUS").find("\"in_progress\":1")!=std::string::npos);
        Check(request("STATUS").find("blocked_main_thread")!=std::string::npos);
        Check(request("FRAME 1 0").find("unavailable")!=std::string::npos);
    }
    Check(request("FRAME 1 0").find("blocked_main_thread")!=std::string::npos);
    Check(request("DRAWS 1 0").find("\"draw_calls\":[]")!=std::string::npos);
    Check(request("STOP").find("true")!=std::string::npos);
    Check(request("STATUS").find("\"enabled\":false")!=std::string::npos);
    Check(request("malformed").find("error")!=std::string::npos);
    close(fd);
    std::cout<<"UDP queries during unfinished frame, port conflict, paging and stop passed\n";
}
