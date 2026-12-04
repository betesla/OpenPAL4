#include "core/scene/arena_source.h"
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> std::uint64_t TimeUs(F&& action){
    const auto start=std::chrono::steady_clock::now();action();
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now()-start).count());
}
std::size_t CountText(std::string_view text,std::string_view needle){
    std::size_t count=0,offset=0;
    while((offset=text.find(needle,offset))!=std::string_view::npos){++count;offset+=needle.size();}
    return count;
}
void Audit(const std::filesystem::path& game_data,std::string_view area){
    ArenaSource source(game_data);
    (void)source.ReadOriginalWorld("CombatWorld",area);
    const std::string directory="gamedata\\PALWorld\\CombatWorld\\"+std::string(area)+"\\";
    for(const auto* kind:{"trans","clip","clipNA","water","sky"}){
        const auto member=std::string(area)+"_"+kind+".dff";
        std::optional<std::vector<std::uint8_t>> probe;
        const auto presence_us=TimeUs([&]{probe=source.ReadObjectMember(directory,member);});
        if(!probe){std::cout<<"area="<<area<<" kind="<<kind<<" present=0 probe_us="<<presence_us<<'\n';continue;}
        if(std::string_view(kind)=="water"){
            std::cout<<"area="<<area<<" kind=water present=1 probe_us="<<presence_us
                     <<" decoded_bytes="<<probe->size()<<" production_result=owner_missing_throw\n";
            break;
        }
        Scene environment;
        const auto environment_us=TimeUs([&]{environment=source.ReadOriginalEnvironment("CombatWorld",area,kind);});
        std::ostringstream read_token;read_token<<"\"member\":"<<std::quoted(std::string(area)+"\\"+member);
        std::ostringstream report;source.WriteReport(report);
        const auto reads=CountText(report.str(),read_token.str());
        Check(reads==2,"Combat environment DFF did not produce exactly two original CPK reads");
        std::cout<<"area="<<area<<" kind="<<kind<<" present=1 probe_us="<<presence_us
                 <<" environment_us="<<environment_us<<" repeated_member_bytes="<<2*probe->size()
                 <<" source_read_count="<<reads<<" vertices="<<environment.vertices.size()
                 <<" draws="<<environment.draws.size()<<'\n';
    }
}
}
int main(int argc,char** argv){
    try{
        if(argc<3)throw std::invalid_argument("usage: combat_world_environment_read_audit GAME_DATA AREA...");
        const std::filesystem::path game_data(argv[1]);
        for(int i=2;i<argc;++i)Audit(game_data,argv[i]);
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
