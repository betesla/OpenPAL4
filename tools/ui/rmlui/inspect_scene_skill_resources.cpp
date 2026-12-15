#include "core/resources/native_package_archive.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

// Read-only source inventory for the scene skill resource adapters. Does not
// start RenderWare/UI, change saves, or export proprietary resource contents.
int main(int argc,char** argv)try{
    if(argc!=2)throw std::invalid_argument("provide original game directory");
    pal4::NativePackageArchive objects;
    const auto path=std::filesystem::path(argv[1])/"gamedata/palobject.cpk";
    if(!objects.Open(path.string().c_str()))throw std::runtime_error("PALObject package unavailable");
    for(const auto* model:{"M001","OM05"}){
        std::cout<<"model="<<model<<'\n';
        const auto files=objects.ListFiles(model);
        if(files.empty())throw std::runtime_error("scene skill source directory absent");
        for(const auto& file:files){
            const auto member=std::string(model)+"\\"+file;
            const auto bytes=objects.ReadLoadedMember(member.c_str());
            if(!bytes)throw std::runtime_error("scene skill source member could not be read: "+member);
            std::cout<<member<<" bytes="<<bytes->size()<<'\n';
        }
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
