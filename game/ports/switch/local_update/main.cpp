#include <switch.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>
namespace fs=std::filesystem;
struct Entry{std::string hash,member;};
std::string Hash(const std::string& path){
    FILE* f=std::fopen(path.c_str(),"rb");if(!f)return {};
    Sha256Context c;sha256ContextCreate(&c);std::array<unsigned char,65536> block{};std::size_t n;
    while((n=std::fread(block.data(),1,block.size(),f)))sha256ContextUpdate(&c,block.data(),n);
    const bool valid=!std::ferror(f);std::fclose(f);if(!valid)throw std::runtime_error("read failed: "+path);
    std::array<unsigned char,32> digest{};sha256ContextGetHash(&c,digest.data());std::string result;
    constexpr char hex[]="0123456789abcdef";for(auto b:digest){result+=hex[b>>4];result+=hex[b&15];}return result;
}
void Copy(const std::string& source,const std::string& destination){
    FILE* in=std::fopen(source.c_str(),"rb");if(!in)throw std::runtime_error("open source failed");
    FILE* out=std::fopen(destination.c_str(),"wb");if(!out){std::fclose(in);throw std::runtime_error("open output failed");}
    std::array<unsigned char,65536> block{};std::size_t n;bool valid=true;
    while((n=std::fread(block.data(),1,block.size(),in)))if(std::fwrite(block.data(),1,n,out)!=n){valid=false;break;}
    valid=valid && !std::ferror(in);std::fclose(in);
    if(std::fflush(out)!=0 || fsync(fileno(out))!=0)valid=false;
    if(std::fclose(out)!=0)valid=false;
    if(!valid)throw std::runtime_error("copy failed: "+destination);
}
int main(){
    consoleInit(nullptr);bool success=false;FILE* log=nullptr;
    try{
        if(R_FAILED(romfsInit()))throw std::runtime_error("romfs unavailable");
        std::ifstream manifest("romfs:/files.txt");std::vector<Entry> entries;Entry e;
        while(manifest>>e.hash>>e.member){
            if(e.hash.size()!=64 || e.hash.find_first_not_of("0123456789abcdef")!=std::string::npos || e.member.find("..")!=std::string::npos || e.member.empty() || e.member.front()=='/' || e.member.find(':')!=std::string::npos || (e.member!="pal4_test.nro" && !e.member.starts_with("PAL4/cache/arena/Q01/Q01/")))throw std::runtime_error("invalid update entry");
            for(const auto& old:entries)if(old.member==e.member)throw std::runtime_error("duplicate update entry");
            if(Hash("romfs:/payload/"+e.member)!=e.hash)throw std::runtime_error("payload hash mismatch: "+e.member);
            entries.push_back(e);
        }
        if(entries.size()!=5 || entries.back().member!="PAL4/cache/arena/Q01/Q01/arena.p4d")throw std::runtime_error("incomplete update manifest");
        fs::create_directories("sdmc:/switch/pal4-test/debug");log=std::fopen("sdmc:/switch/pal4-test/debug/update-028.log","w");
        if(!log)throw std::runtime_error("cannot open update log");
        for(const auto& item:entries){
            const std::string target="sdmc:/switch/pal4-test/"+item.member;
            std::printf("Checking %s\n",item.member.c_str());consoleUpdate(nullptr);
            if(Hash(target)!=item.hash){
                fs::create_directories(fs::path(target).parent_path());const auto temporary=target+".local-update",backup=target+".before-local028";
                Copy("romfs:/payload/"+item.member,temporary);
                if(Hash(temporary)!=item.hash)throw std::runtime_error("SD readback mismatch: "+item.member);
                const bool exists=fs::exists(target);
                if(exists){if(fs::exists(backup))throw std::runtime_error("backup already exists: "+item.member);fs::rename(target,backup);}
                try{fs::rename(temporary,target);}catch(...){if(exists)fs::rename(backup,target);throw;}
            }
            std::fprintf(log,"verified %s %s\n",item.hash.c_str(),item.member.c_str());std::fflush(log);
        }
        std::fprintf(log,"complete version=0.2.8\n");std::fflush(log);
        if(!envHasNextLoad() || R_FAILED(envSetNextLoad("sdmc:/switch/pal4-test/pal4_test.nro","sdmc:/switch/pal4-test/pal4_test.nro")))throw std::runtime_error("installed; please launch PAL4 Chapter Test from hbmenu");
        success=true;
    }catch(const std::exception& error){std::printf("\n%s\nPress + to exit.\n",error.what());if(log){std::fprintf(log,"error=%s\n",error.what());std::fflush(log);}}
    if(log)std::fclose(log);
    if(!success){PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_Plus)break;consoleUpdate(nullptr);}}
    romfsExit();consoleExit(nullptr);return success?0:1;
}
