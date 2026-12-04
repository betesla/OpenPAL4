#include "ports/windows_rw/input/paired_gamepad_feed.h"
#include "core/session/native_modern_gamepad.h"
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main(){try{
    const auto name="Local\\OpenPAL4-feed-test-"+std::to_string(GetCurrentProcessId());
    const auto mapping=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(pal4::paired::Shared),name.c_str());
    Check(mapping!=nullptr,"create test mapping");
    auto* shared=static_cast<pal4::paired::Shared*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(pal4::paired::Shared)));
    Check(shared!=nullptr,"map test feed");std::memset(shared,0,sizeof(*shared));
    _putenv_s(pal4::paired::kEnvironment,name.c_str());
    pal4::paired::Payload value;value.tick=GetTickCount();value.packet=91;value.enabled=1;value.connected=1;
    value.pad.wButtons=0x1001;value.pad.sThumbLX=-17000;value.pad.sThumbLY=23000;value.pad.sThumbRX=5000;value.pad.bRightTrigger=255;
    pal4::paired::Publish(*shared,value);
    {
        pal4::paired::Reader original(pal4::paired::Consumer::original),rebuilt(pal4::paired::Consumer::rebuilt);
        XINPUT_STATE a{},b{};
        Check(original.GetState(&a)==ERROR_SUCCESS && rebuilt.GetState(&b)==ERROR_SUCCESS &&
              std::memcmp(&a,&b,sizeof(a))==0 && a.dwPacketNumber==91,"both consumers read identical packet and controller bytes");
        Check(shared->original_seen==91 && shared->rebuilt_seen==91,"separate acknowledgement slots identify both actual reads");
        auto device=pal4::CreateModernGamepadDevice();const auto sample=device->Poll();
        Check(std::string(device->Backend())=="Paired" && sample.connected && sample.left_x==-17000 && sample.left_y==23000 &&
            sample.right_x==5000 && sample.buttons[0] && sample.buttons[7] && sample.dpad[0],"rebuilt real device adapter consumes the published packet without SDL or XInput");
        value.enabled=0;value.tick=GetTickCount();pal4::paired::Publish(*shared,value);
        Check(original.GetState(&a)!=ERROR_SUCCESS && rebuilt.GetState(&b)!=ERROR_SUCCESS && !device->Poll().connected,
              "pause or unrelated foreground neutralizes both games");
        value.enabled=1;value.tick=GetTickCount()-501u;pal4::paired::Publish(*shared,value);
        Check(original.GetState(&a)!=ERROR_SUCCESS && !device->Poll().connected,"dead publisher cannot leave a held controller state");
        value.tick=GetTickCount();value.version=99;pal4::paired::Publish(*shared,value);
        Check(rebuilt.GetState(&b)!=ERROR_SUCCESS,"incompatible protocol is rejected");
    }
    _putenv_s(pal4::paired::kEnvironment,"");UnmapViewOfFile(shared);CloseHandle(mapping);
    std::cout<<"paired controller packet identity, actual device adapter, pause, stale feed and protocol checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
