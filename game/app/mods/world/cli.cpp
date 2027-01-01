#include "world.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc!=2) {
        std::cerr<<"pal4_mod_world <world-root>\n";
        return 2;
    }
    void* session=nullptr;
    char reply[65536]{};
    const auto root=std::filesystem::absolute(argv[1]).u8string();
    const auto open=nlohmann::json{{"op","open"},{"root",std::string(root.begin(),root.end())}}.dump();
    const int rc=pal4_world_v1(&session,open.c_str(),reply,sizeof(reply));
    std::cout<<reply<<std::endl;
    if (rc) return rc;
    std::string line;
    while (session && std::getline(std::cin,line)) {
        pal4_world_v1(&session,line.c_str(),reply,sizeof(reply));
        std::cout<<reply<<std::endl;
    }
    if (session) pal4_world_v1(&session,R"({"op":"exit"})",reply,sizeof(reply));
}
