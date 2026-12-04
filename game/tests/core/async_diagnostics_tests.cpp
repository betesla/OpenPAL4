#include "core/base/async_diagnostics.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using pal4::portable::AsyncDiagnostics;
namespace {
void Check(bool value){if(!value)throw std::runtime_error("async diagnostics contract failed");}
std::string Read(const std::filesystem::path& path){std::ifstream in(path);return {std::istreambuf_iterator<char>(in),{}};}
}
int main(){try{
    const auto temporary=std::filesystem::temp_directory_path();
    const auto directory=temporary/("pal4-async-diagnostics-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(std::filesystem::create_directory(directory));
    {
        AsyncDiagnostics writer;Check(writer.Ready());
        Check(writer.Submit((directory/"missing"/"directory").string(),"bad","bad"));
        const auto timeout=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!writer.Failures() && std::chrono::steady_clock::now()<timeout)std::this_thread::yield();
        Check(writer.Failures()>0);
        for(unsigned i=0;i<200;++i)Check(writer.Submit(directory.string(),std::to_string(i),"perf-"+std::to_string(i)));
    }
    Check(Read(directory/"status.json")=="199");
    Check(Read(directory/"performance.json")=="perf-199");
    Check(std::filesystem::equivalent(directory.parent_path(),temporary) && directory.filename().string().starts_with("pal4-async-diagnostics-"));
    std::filesystem::remove_all(directory);
    std::cout<<"async diagnostics error recovery, bounded latest sample and shutdown drain passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
