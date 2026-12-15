#pragma once
#include "transfer_protocol.h"
#include <switch.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>

namespace pal4::dev {
class UsbUpload {
public:
    UsbUpload(){
        const UsbCommsInterfaceInfo interface{0xff,0x50,0x34};
        if(R_FAILED(usbCommsInitializeEx(1,&interface,0x057e,0x3000)))
            throw std::runtime_error("Cannot initialize P4Dev USB");
    }
    ~UsbUpload(){usbCommsExit();}
    UsbUpload(const UsbUpload&)=delete;
    UsbUpload& operator=(const UsbUpload&)=delete;

    UploadHeader Header(PadState& pad,bool first){
        for(;;){
            while(R_FAILED(usbDsWaitReady(poll_ns)))CheckCancel(pad);
            u32 request{};
            if(R_FAILED(usbCommsReadAsync(buffer.data(),header_bytes,&request,0))){
                if(!first)throw std::runtime_error("Cannot post USB header read");
                CheckCancel(pad);
                svcSleepThread(poll_ns);
                continue;
            }
            auto* event=usbCommsGetReadCompletionEvent(0);
            if(first){
                while(R_FAILED(eventWait(event,poll_ns)))CheckCancel(pad);
            }else if(R_FAILED(eventWait(event,io_ns))){
                throw std::runtime_error("USB batch timed out");
            }
            u32 received{};
            const auto result=usbCommsGetReadResult(request,&received,0);
            // A Windows USB driver can briefly reset the connection as it
            // claims the interface. Rearm before any upload has started.
            if(first && (R_FAILED(result) || received==0)){
                CheckCancel(pad);
                svcSleepThread(poll_ns);
                continue;
            }
            if(R_FAILED(result) || received!=header_bytes)
                throw std::runtime_error("Incomplete P4Dev USB header");
            const std::string_view packet(buffer.data(),received);
            const auto end=packet.find('\0');
            if(end==packet.npos)throw std::runtime_error("Unterminated P4Dev USB header");
            return ParseUpload(std::string(packet.substr(0,end)),true);
        }
    }

    std::size_t Read(char* out,std::size_t size){
        const auto limit=std::min(size,buffer.size());
        u32 request{},received{};
        if(R_FAILED(usbCommsReadAsync(buffer.data(),limit,&request,0)) ||
           R_FAILED(eventWait(usbCommsGetReadCompletionEvent(0),io_ns)) ||
           R_FAILED(usbCommsGetReadResult(request,&received,0)) || received>limit)
            return 0;
        std::memcpy(out,buffer.data(),received);
        return received;
    }

    bool Reply(std::string_view text){
        if(!can_reply || text.size()>reply_buffer.size())return false;
        std::memcpy(reply_buffer.data(),text.data(),text.size());
        u32 request{},sent{};
        can_reply=R_SUCCEEDED(usbCommsWriteAsync(reply_buffer.data(),text.size(),&request,0)) &&
               R_SUCCEEDED(eventWait(usbCommsGetWriteCompletionEvent(0),io_ns)) &&
               R_SUCCEEDED(usbCommsGetWriteResult(request,&sent,0)) && sent==text.size();
        return can_reply;
    }
private:
    static void CheckCancel(PadState& pad){
        padUpdate(&pad);
        if(!appletMainLoop() || (padGetButtonsDown(&pad)&HidNpadButton_Plus))
            throw std::runtime_error("USB upload cancelled");
    }
    static constexpr std::size_t header_bytes=128;
    static constexpr u64 poll_ns=100'000'000,io_ns=5'000'000'000;
    bool can_reply=true;
    alignas(4096) std::array<char,4096> buffer{};
    alignas(4096) std::array<char,4096> reply_buffer{};
};
}
