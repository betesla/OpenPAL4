#include "core/scene/arena_source.h"
#include <cstring>
#include <stdexcept>
namespace pal4::portable {
std::optional<FogConfigState> ArenaSource::ReadOriginalFogConfig(std::string_view world,std::string_view scene){
    const auto path="gamedata\\PALWorld\\"+std::string(world)+"\\"+std::string(scene)+"\\";
    const auto member=std::string(scene)+"_fog";auto bytes=ReadObjectMember(path,member);
    if(!bytes)return {};
    if(bytes->size()<21)throw std::runtime_error("truncated original scene fog record: "+member);
    struct File final:IFogConfigFileRuntime {
        const std::vector<std::uint8_t>& bytes;std::string_view name;std::size_t cursor{};bool opened{};
        File(const std::vector<std::uint8_t>& b,std::string_view n):bytes(b),name(n){}
        std::uintptr_t Open(std::string_view path,std::string_view mode)override{
            if(opened||path!=name||mode!="r")throw std::logic_error("foreign original fog open");
            opened=true;return 1;
        }
        void Read(std::uintptr_t file,void* destination,std::uint32_t size,std::uint32_t count)override{
            const auto length=std::uint64_t(size)*count;
            if(!opened||file!=1||!destination||cursor>bytes.size()||length>bytes.size()-cursor)throw std::logic_error("foreign or truncated original fog read");
            std::memcpy(destination,bytes.data()+cursor,static_cast<std::size_t>(length));cursor+=static_cast<std::size_t>(length);
        }
        void Close(std::uintptr_t file)override{if(!opened||file!=1)throw std::logic_error("foreign original fog close");opened=false;}
    } file(*bytes,member);
    FogConfigState fog;(void)FogConfig::Initialize(fog);
    if(!FogConfig::Load(fog,member,file))throw std::logic_error("present original fog record failed loading");
    return fog;
}
}
