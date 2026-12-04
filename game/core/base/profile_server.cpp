#include "core/base/profile_server.h"
#include "core/base/frame_profile.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
namespace pal4::portable::profile {
Server::Server(unsigned short port) {
    fd_=socket(AF_INET,SOCK_DGRAM,0);if(fd_<0)return;
    sockaddr_in address{};address.sin_family=AF_INET;address.sin_port=htons(port);address.sin_addr.s_addr=htonl(INADDR_ANY);
    if(bind(fd_,reinterpret_cast<sockaddr*>(&address),sizeof(address)) || fcntl(fd_,F_SETFL,O_NONBLOCK)<0){close(fd_);fd_=-1;return;}
    try{worker_=std::thread([this]{
        while(!stop_.load()){
            fd_set read_set;FD_ZERO(&read_set);FD_SET(fd_,&read_set);timeval timeout{0,50000};
            if(select(fd_+1,&read_set,nullptr,nullptr,&timeout)<=0)continue;
            char command[128]{};sockaddr_in peer{};socklen_t size=sizeof(peer);
            const auto n=recvfrom(fd_,command,sizeof(command)-1,0,reinterpret_cast<sockaddr*>(&peer),&size);
            if(n<=0)continue;
            try{
                const auto reply=recorder.Request(std::string_view(command,static_cast<std::size_t>(n)));
                sendto(fd_,reply.data(),reply.size(),0,reinterpret_cast<sockaddr*>(&peer),size);
            }catch(const std::exception&){/* A diagnostic request must not terminate gameplay. */}
        }
    });}catch(...){close(fd_);fd_=-1;}
}
Server::~Server(){stop_=true;if(worker_.joinable())worker_.join();if(fd_>=0)close(fd_);}
}
