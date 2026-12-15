#pragma once
// Host-only libnx boundary for testing the actual recovery implementation.
// It does not emulate Horizon CPU exception delivery or loader teardown.
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string>
using Result=std::uint32_t;
constexpr unsigned Module_Libnx=345,LibnxError_NotInitialized=1;
#define MAKERESULT(module,desc) ((module)|((desc)<<9))
#define R_SUCCEEDED(result) ((result)==0)
struct FsFileSystem {};
struct FsFile { int fd{-1}; };
struct TestRegister { std::uint64_t x{}; };
struct ThreadExceptionDump { std::uint32_t error_desc{};TestRegister pc,lr,sp,far; };
constexpr unsigned FsWriteOption_Flush=1,FsOpenMode_Write=2;
extern bool test_loader_supported;
extern bool test_handoff_failure;
extern bool test_handoff_forbidden;
extern bool test_write_failure;
inline bool envHasNextLoad(){return test_loader_supported;}
inline Result envSetNextLoad(const char* path,const char*){
    // Detect attempts to configure the loader from the damaged process path.
    if(test_handoff_forbidden)::_exit(98);
    if(test_handoff_failure)return 123;
    const auto fd=open("nextload.txt",O_CREAT|O_TRUNC|O_WRONLY,0600);
    if(fd<0)return 1;
    const auto length=std::char_traits<char>::length(path);
    const auto count=write(fd,path,length);close(fd);
    return count==static_cast<ssize_t>(length)?0:1;
}
inline std::uint64_t armGetSystemTick(){return 42;}
inline Result fsOpenSdCardFileSystem(FsFileSystem*){return 0;}
inline std::string HostPath(const char* path){return std::string("sdmc:")+path;}
inline Result fsFsCreateDirectory(FsFileSystem*,const char* path){return mkdir(HostPath(path).c_str(),0700)==0?0:1;}
inline Result fsFsCreateFile(FsFileSystem*,const char* path,std::int64_t size,unsigned){
    const auto fd=open(HostPath(path).c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);
    if(fd<0)return 1;
    const auto result=ftruncate(fd,size);close(fd);return result==0?0:1;
}
inline Result fsFsOpenFile(FsFileSystem*,const char* path,unsigned,FsFile* out){
    out->fd=open(HostPath(path).c_str(),O_WRONLY);return out->fd<0?1:0;
}
inline Result fsFileSetSize(FsFile* file,std::int64_t size){return ftruncate(file->fd,size)==0?0:1;}
inline Result fsFileWrite(FsFile* file,std::int64_t offset,const void* data,std::uint64_t count,unsigned){
    if(test_write_failure)return 456;
    const auto written=pwrite(file->fd,data,count,offset);(void)fsync(file->fd);
    return written==static_cast<ssize_t>(count)?0:1;
}
inline void fsFileClose(FsFile* file){close(file->fd);}
inline void fsFsClose(FsFileSystem*){}
