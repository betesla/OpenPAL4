#include "dev_control.h"
#include "transfer_protocol.h"
#include "online_update.h"
#include <cstdlib>
#include <iostream>
using namespace pal4::dev;
void Check(bool condition){if(!condition){std::cerr<<"dev launcher contract failed\n";std::exit(1);}}
int main(){
    const std::string hash(64,'a');
    Check(ParseUpload("PAL4PUT1 128 "+hash).bytes==128);
    const auto release=ParseOnlineRelease("PAL4VK1 42 128 "+hash);
    Check(release.version==42 && release.artifact.bytes==128 && release.artifact.sha256==hash);
    for(const auto& invalid:{"PAL4VK1 0 128 "+hash,"PAL4VK1 1 127 "+hash,
            "PAL4VK1 42 128 "+hash+"\nextra","PAL4VK1 42 128 "+std::string(64,'A')}){
        bool rejected=false;try{ParseOnlineRelease(invalid);}catch(const std::exception&){rejected=true;}Check(rejected);
    }
    for(const auto& invalid:{"PAL4PUT1 1 "+hash,"PAL4PUT1 -1 "+hash,std::string("PAL4PUT1 128 BAD"),"PAL4PUT1 128 "+hash+" trailing"}){
        bool rejected=false;try{ParseUpload(invalid);}catch(const std::exception&){rejected=true;}Check(rejected);
    }
    char name[]="game",argument[]="--pal4-dev-build=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    char* argv[]{name,argument};Check(ArtifactArgument(2,argv)==hash);
    argument[20]='z';Check(ArtifactArgument(2,argv).empty());
    Control control("pal4","test",true,hash,36786,[](std::string_view request){return request=="DIAG OPEN error"?"{\"active\":true,\"message\":\"func2006\"}":"{}";});Check(control.Listening());control.SetReady(true);
    const int fd=socket(AF_INET,SOCK_DGRAM,0);timeval timeout{1,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
    sockaddr_in peer{};peer.sin_family=AF_INET;peer.sin_port=htons(36786);peer.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    auto send=[&](std::string_view command){Check(sendto(fd,command.data(),command.size(),0,reinterpret_cast<sockaddr*>(&peer),sizeof(peer))>0);char reply[4096]{};const auto n=recv(fd,reply,sizeof(reply),0);Check(n>0);return std::string(reply,static_cast<std::size_t>(n));};
    Check(send("STATUS").find("\"ready\":true")!=std::string::npos);
    Check(send("DIAG OPEN error").find("func2006")!=std::string::npos);
    Check(send("LAUNCH").find("false")!=std::string::npos);
    Check(send("RETURN_TO_LAUNCHER").find("true")!=std::string::npos);Check(control.ReturnRequested());close(fd);
    Control launcher("launcher","test",true,{},36787);Check(launcher.Request("LAUNCH").find("false")!=std::string::npos);
    launcher.SetReady(true);Check(launcher.Request("LAUNCH").find("false")!=std::string::npos);Check(!launcher.LaunchRequested());
    Check(launcher.Request("LAUNCH_VULKAN").find("false")!=std::string::npos);
    launcher.SetVulkanReady(true);Check(launcher.Request("LAUNCH_VULKAN\n").find("true")!=std::string::npos);
    Check(launcher.VulkanLaunchRequested());launcher.CancelVulkanLaunch();Check(!launcher.VulkanLaunchRequested());
    Check(launcher.Request("LAUNCH_VULKAN_SAVE90").find("true")!=std::string::npos);
    Check(launcher.VulkanLaunchRequested() && launcher.VulkanLoadTestSave());launcher.CancelVulkanLaunch();
    Check(launcher.Request("DIAG VULKAN_PROBE").find("false")!=std::string::npos);
    launcher.SetVulkanReady(false);Check(launcher.Request("LAUNCH_VULKAN").find("false")!=std::string::npos);
    Check(control.Request("LAUNCH_VULKAN").find("false")!=std::string::npos);
    Control unsupported("pal4","test",false,{},36788);Check(unsupported.Request("RETURN_TO_LAUNCHER").find("false")!=std::string::npos);
    std::cout<<"control UDP, role/readiness gates, handoff and upload header validation passed\n";
}
