#include "dev_control.h"
#include "transfer_protocol.h"
#include "artifact_install.h"
#include "online_update.h"
#include "resource_upload.h"
#include "recovery_record.h"
#include <switch.h>
#include <array>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#ifdef __SWITCH__
#include "usb_upload.h"
#endif
#ifdef PAL4_P4DEV_GUI
#include "launcher_gui.h"
#endif

namespace {
using namespace pal4::dev;

#ifdef __SWITCH__
template<typename Report>
void ReceiveUsb(PadState& pad,Report report){
    UsbUpload usb;
    std::filesystem::path transaction;
    try{
        bool first=true;
        for(;;){
            const auto header=usb.Header(pad,first);
            if(header.done){
                if(first)throw std::runtime_error("empty USB batch");
                if(!usb.Reply("{\"done\":true}\n"))throw std::runtime_error("USB client disconnected");
                report("USB batch verified.");
                return;
            }
            if(!first && !header.batch)throw std::runtime_error("invalid USB batch command");
            first=false;
            std::string target=vulkan_game_path;
            if(header.kind!=UploadKind::Nro){
                if(!usb.Reply("{\"path\":true}\n"))throw std::runtime_error("USB client disconnected");
                std::string relative(header.path_bytes,'\0');
                if(usb.Read(relative.data(),relative.size())!=relative.size())
                    throw std::runtime_error("incomplete resource path");
                target=ResourceUploadTarget(header.kind,relative);
            }
            transaction=std::filesystem::path("sdmc:/switch/pal4-dev")/
                ("usb-install-"+std::to_string(armGetSystemTick()));
            if(!std::filesystem::create_directory(transaction))
                throw std::runtime_error("cannot create USB transaction directory");
            const auto started=armGetSystemTick();
            std::uint64_t transferred=0,updated=0;
            const auto hash=ReceiveArtifact(header,target.c_str(),
                [&](char* buffer,std::size_t size){
                    const auto count=usb.Read(buffer,size);
                    transferred+=count;
                    const auto elapsed=armTicksToNs(armGetSystemTick()-started);
                    if(transferred==header.bytes){
                        report("USB received. Verifying the SD card copy...");
                    }else if(elapsed-updated>=500'000'000){
                        updated=elapsed;
                        const auto rate=transferred*1'000'000'000/elapsed/1024;
                        report("USB upload "+std::to_string(transferred*100/header.bytes)+"%  |  "+
                               std::to_string(rate)+" KiB/s");
                    }
                    return count;
                },
                [&](std::string_view reply){return usb.Reply(reply);},transaction);
            std::filesystem::remove(transaction);
            if(!usb.Reply("{\"ok\":true,\"sha256\":\""+hash+"\"}\n"))
                throw std::runtime_error("File installed, but USB acknowledgement failed");
            report(header.kind==UploadKind::Nro?"USB NRO verified. Select Play PAL4.":
                   "USB file verified: "+target);
            if(!header.batch)return;
        }
    }catch(const std::exception& error){
        if(!transaction.empty()){
            std::error_code cleanup;
            std::filesystem::remove(transaction,cleanup);
        }
        std::ostringstream reply;
        reply<<"{\"ok\":false,\"error\":"<<std::quoted(error.what())<<"}\n";
        usb.Reply(reply.str());
        throw;
    }
}
#endif

}
int main(){
    fsdevMountSdmc();
    const auto backup=std::filesystem::path(std::string(vulkan_game_path)+".previous");
    std::error_code recovery_error;
    if(!std::filesystem::exists(vulkan_game_path,recovery_error) && !recovery_error &&
       std::filesystem::is_regular_file(backup,recovery_error))
        std::filesystem::rename(backup,vulkan_game_path,recovery_error);
#ifdef PAL4_P4DEV_GUI
    LauncherGui gui;
    const bool graphical=gui.Available();
#else
    constexpr bool graphical=false;
#endif
    if(!graphical)consoleInit(nullptr);
    const auto refresh=[&]{
#ifdef PAL4_P4DEV_GUI
        if(graphical){gui.Update();return;}
#endif
        consoleUpdate(nullptr);
    };
    const auto report=[&](std::string_view message){
#ifdef PAL4_P4DEV_GUI
        if(graphical){gui.Status(message);return;}
#endif
        std::printf("%.*s\n",static_cast<int>(message.size()),message.data());
    };
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);PadState pad;padInitializeDefault(&pad);
    const bool network=R_SUCCEEDED(socketInitializeDefault());
    if(!network)report("Network unavailable; local launch and USB remain available.");
    Result handoff_result=0;
    {
        Control control("launcher",PAL4_P4DEV_VERSION,envHasNextLoad(),{},control_port,[&](std::string_view command){
            return command=="LAST_ERROR"?ReadRecoveryJson():"{\"ok\":false,\"error\":\"unknown launcher diagnostic\"}";
        });
        control.SetReady(std::filesystem::exists(vulkan_game_path));
        control.SetVulkanReady(std::filesystem::exists(vulkan_game_path));
        if(!graphical)std::printf("P4Dev %s\nUDP control: %u (%s)\nHandoff: %s\nA: play PAL4\nX: check for updates\nB: USB upload\nPlus: exit\n",PAL4_P4DEV_VERSION,control_port,control.Listening()?"ready":"failed",envHasNextLoad()?"supported":"unavailable");
        report(std::filesystem::exists(vulkan_game_path)?"PAL4 Vulkan ready.":"PAL4 Vulkan not installed.");
        while(appletMainLoop()){
            padUpdate(&pad);const auto buttons=padGetButtonsDown(&pad);if(buttons&HidNpadButton_Plus)break;
            bool vulkan=(buttons&HidNpadButton_A)!=0;
            bool update=(buttons&HidNpadButton_X)!=0;
#ifdef __SWITCH__
            bool usb=(buttons&HidNpadButton_B)!=0;
#endif
#ifdef PAL4_P4DEV_GUI
            if(graphical){
                const auto action=gui.Input(buttons);
                if(action==GuiAction::Exit)break;
                vulkan=action==GuiAction::Vulkan;
                usb=action==GuiAction::Usb;
                update=action==GuiAction::Update;
            }
#endif
            if(update){
                if(!OnlineUpdateConfigured())report("Update service is not configured.");
                else if(!network)report("Network unavailable. The installed game can still be played.");
                else{
                    control.SetReady(false);control.SetVulkanReady(false);
                    control.CancelVulkanLaunch();
                    u64 last{};
                    std::string current_phase;
                    std::ofstream update_log("sdmc:/switch/pal4-dev/update.log",std::ios::trunc);
                    const auto log_update=[&](std::string_view message){update_log<<message<<'\n'<<std::flush;};
                    try{
                        const auto progress=[&](std::string_view phase,std::uint64_t bytes,std::uint64_t total){
                            if(!appletMainLoop())return false;
                            padUpdate(&pad);
                            if(padGetButtonsDown(&pad)&HidNpadButton_Plus)return false;
                            const auto now=armTicksToNs(armGetSystemTick());
                            if(current_phase!=phase)log_update(phase);
                            if(current_phase!=phase || now-last>=250'000'000){
                                last=now;current_phase=phase;
                                const auto count=total?" ("+std::to_string(bytes*100/total)+"%)":"";
                                report(current_phase+count+". + cancels");
                                refresh();
                            }
                            return true;
                        };
                        const auto result=UpdateVulkan(vulkan_game_path,progress);
                        log_update(result);
                        report(result);
                    }catch(const std::exception& error){
                        const auto message=std::string("Update failed: ")+error.what();
                        log_update(message);
                        report(message);
                    }
                    control.CancelVulkanLaunch();
                    control.SetReady(std::filesystem::exists(vulkan_game_path));
                    control.SetVulkanReady(std::filesystem::exists(vulkan_game_path));
                }
                refresh();
                continue;
            }
#ifdef __SWITCH__
            if(usb){
                control.SetReady(false);control.SetVulkanReady(false);
                control.CancelVulkanLaunch();
                std::ofstream usb_log("sdmc:/switch/pal4-dev/usb-upload.log",std::ios::trunc);
                usb_log<<"Waiting for P4Dev USB upload\n"<<std::flush;
                report("USB: connect the PC and run p4dev_usb.py. Plus cancels while waiting.");
                refresh();
                try{
                    ReceiveUsb(pad,[&](std::string_view message){report(message);refresh();});
                    usb_log<<"USB upload verified\n";
                }catch(const std::exception& error){
                    const auto message=std::string("USB upload failed: ")+error.what();
                    usb_log<<message<<'\n';
                    report(message);
                }
                control.SetReady(std::filesystem::exists(vulkan_game_path));
                control.SetVulkanReady(std::filesystem::exists(vulkan_game_path));
                refresh();
                continue;
            }
#endif
            if(vulkan || control.VulkanLaunchRequested()){
                const bool load_test_save=control.VulkanLaunchRequested() && control.VulkanLoadTestSave();
                control.CancelVulkanLaunch();
                if(!envHasNextLoad() || !std::filesystem::exists(vulkan_game_path)){
                    control.SetVulkanReady(false);report("Vulkan PAL4 handoff unavailable.");
                }else{
                    const auto hash=InstalledHash(vulkan_game_path);
                    if(hash.empty()){report("Cannot verify Vulkan PAL4.");continue;}
                    const auto args=std::string(vulkan_game_path)+" --pal4-dev-build="+hash+(load_test_save?" --load-slot 90":"");
                    handoff_result=envSetNextLoad(vulkan_game_path,args.c_str());
                    if(R_SUCCEEDED(handoff_result))break;
                    report("Vulkan PAL4 launch failed ("+std::to_string(handoff_result)+").");
                }
            }
            refresh();svcSleepThread(16000000);
        }
    }
    if(network)socketExit();
    if(!graphical)consoleExit(nullptr);
    return R_FAILED(handoff_result)?1:0;
}
