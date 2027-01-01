#include "app/mods/mod_runtime.h"
#include "app/mods/dev_provider.h"
#include "core/combat/physical_provider.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv) try {
    if(argc==2 && std::string(argv[1])=="no-root") {
        if(pal4::mods::AcquireModRuntime() || pal4::AcquirePhysicalProvider() || pal4::mods::HasModRuntime())
            throw std::runtime_error("unconfigured runtime unexpectedly active");
        return 0;
    }
    if(argc==2 && std::string(argv[1])=="invalid-root") {
        try {(void)pal4::mods::AcquireModRuntime();}
        catch(const std::exception& e) {
            const std::string message=e.what();
            if(message.find("Missing engine pal4_combat_host")!=std::string::npos ||
               message.find("Missing pal4_combat_v1")!=std::string::npos)
                throw std::runtime_error("host ABI unavailable; invalid-root was not exercised");
            return 0;
        }
        throw std::runtime_error("configured invalid root was silently ignored");
    }
    auto runtime=pal4::mods::AcquireModRuntime();
    if(!runtime || !pal4::mods::HasModRuntime())throw std::runtime_error("test requires PAL4_MOD_ROOT");
    auto first=pal4::AcquirePhysicalProvider(),second=pal4::AcquirePhysicalProvider();
    if(!first || first!=second)throw std::runtime_error("battle adapter was not shared");
    first.reset();second.reset();
    auto status=nlohmann::json::parse(pal4::mods::DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))throw std::runtime_error("runtime died with battle adapter");
    runtime.reset();
    status=nlohmann::json::parse(pal4::mods::DevRequest(R"({"op":"status"})"));
    if(!status.contains("error") || pal4::mods::HasModRuntime())
        throw std::runtime_error("runtime outlived last application lease");
    std::cout<<"application runtime lifetime passed\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
