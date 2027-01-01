#include <fstream>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace pal4::sdl_game {
bool ReadReserveHeadroom(){
        // Do not commit an emergency buffer on already constrained devices.
        // The vector storage stays cold until the first failed read allocation.
#ifdef _WIN32
        MEMORYSTATUSEX m{};m.dwLength=sizeof m;
        return GlobalMemoryStatusEx(&m) && m.ullAvailPhys>=512ull*1024*1024 &&
               m.ullAvailPageFile>=512ull*1024*1024 && m.ullAvailVirtual>=512ull*1024*1024;
#elif defined(__ANDROID__) || defined(__linux__)
        std::ifstream input("/proc/meminfo");
        std::string name,unit;
        unsigned long long kib{};
        while(input>>name>>kib>>unit)if(name=="MemAvailable:")return unit=="kB" && kib>=512u*1024;
#endif
        return false;
    }
}
