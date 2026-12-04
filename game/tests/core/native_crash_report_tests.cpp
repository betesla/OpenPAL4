#include "core/session/native_crash_report.h"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <stdexcept>
#include <cstdlib>
#include <cstring>
#include <iostream>

int main(int argc,char** argv){
    if(argc==4 && std::string(argv[1])=="--child"){
        SetEnvironmentVariableW(L"PAL4_REPORT_ROOT",std::filesystem::path(argv[3]).c_str());
        const auto inputs=std::filesystem::path(argv[3])/"inputs";
        std::filesystem::create_directories(inputs/"save");
        std::filesystem::create_directories(inputs/"logs");
        std::ofstream(inputs/"save"/"0.dat",std::ios::binary)<<"synthetic loaded save";
        std::ofstream(inputs/"logs"/"CEGUI.log")<<"synthetic UI log";
        std::ofstream(inputs/"logs"/"CombatNSkill.log")<<"synthetic combat log";
        std::ofstream(inputs/"logs"/"stdout.log")<<"synthetic stdout";
        std::ofstream(inputs/"logs"/"stderr.log")<<"synthetic stderr";
        SetEnvironmentVariableW(L"PAL4_REPORT_SESSION_DIR",(inputs/"logs").c_str());
        const auto config=(inputs/"config.cfg").string();
        pal4::NativeCrashReporter reporter(config.c_str());
        pal4::NativeCrashContext context;context.frame=321;context.story=11000;
        context.loaded_save_slot=0;
        strcpy_s(context.world.data(),context.world.size(),"M01");strcpy_s(context.area.data(),context.area.size(),"1");
        strcpy_s(context.phase.data(),context.phase.size(),"encounter");pal4::NativeCrashReporter::Observe(context);
        pal4::NativeCrashReporter::Input(WM_KEYDOWN,'W',0);
        const std::string mode(argv[2]);
        if(mode=="assertion"){
            pal4::NativeCrashReporter::Failure("assertion","synthetic \"failure\"\nnext line","synthetic.cpp",123);return 3;
        }
        if(mode=="cpp_exception"){
            try{throw std::runtime_error("synthetic cpp");}catch(const std::exception& e){
                pal4::NativeCrashReporter::Failure("cpp_exception",e.what());
                pal4::NativeCrashReporter::Failure("cleanup_exception","secondary cleanup failure");return 4;}
        }
        if(mode=="abort")std::abort();
        if(mode=="native_exception")RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);
        return 5;
    }
    if(argc!=2)return 10;
    wchar_t executable[MAX_PATH]{};GetModuleFileNameW(nullptr,executable,MAX_PATH);
    const auto root=std::filesystem::path(argv[1])/std::to_string(GetCurrentProcessId());std::filesystem::create_directories(root);
    for(const auto* mode:{"assertion","cpp_exception","abort","native_exception"}){
        const auto directory=root/mode;std::filesystem::create_directories(directory);
        const std::wstring command=std::wstring(L"\"")+executable+L"\" --child "+std::filesystem::path(mode).wstring()+L" \""+directory.wstring()+L"\"";
        auto mutable_command=command;STARTUPINFOW startup{sizeof(startup)};PROCESS_INFORMATION process{};
        if(!CreateProcessW(nullptr,mutable_command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process))return 11;
        const auto wait=WaitForSingleObject(process.hProcess,30000);DWORD exit{};GetExitCodeProcess(process.hProcess,&exit);CloseHandle(process.hThread);CloseHandle(process.hProcess);
        if(wait!=WAIT_OBJECT_0 || !exit)return 12;
        unsigned reports{};
        for(const auto& entry:std::filesystem::directory_iterator(directory)){
            const auto report=entry.path()/"report.json";if(!std::filesystem::exists(report))continue;++reports;
            std::ifstream in(report);const std::string text{std::istreambuf_iterator<char>(in),{}};
            if(text.find(std::string("\"kind\":\"")+mode+"\"")==std::string::npos ||
               text.find("\"frame\":321")==std::string::npos || text.find("\"dump\":\"crash.dmp\"")==std::string::npos ||
               text.find("\"world\":\"M01\"")==std::string::npos || text.find("\"key\":87")==std::string::npos)return 13;
            const auto dump=entry.path()/"crash.dmp";if(std::filesystem::file_size(dump)<512)return 14;
            std::ifstream binary(dump,std::ios::binary);char signature[4]{};binary.read(signature,4);if(std::memcmp(signature,"MDMP",4))return 15;
            if(std::string(mode)=="assertion" && (text.find("\\u000a")==std::string::npos || text.find("\"line\":123")==std::string::npos))return 16;
            for(const auto& [name,expected]:{
                std::pair{"loaded-save.dat","synthetic loaded save"},
                std::pair{"CEGUI-tail.log","synthetic UI log"},
                std::pair{"CombatNSkill-tail.log","synthetic combat log"},
                std::pair{"stdout-tail.log","synthetic stdout"},
                std::pair{"stderr-tail.log","synthetic stderr"}}){
                std::ifstream copied(entry.path()/name,std::ios::binary);
                const std::string contents{std::istreambuf_iterator<char>(copied),{}};
                if(contents!=expected)return 18;
            }
        }
        if(reports!=1)return 17;
    }
    std::cout<<"4 real child-process failure reports and valid minidumps passed\n";return 0;
}
