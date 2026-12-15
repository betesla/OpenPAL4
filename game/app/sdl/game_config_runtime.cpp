#include "game_config_runtime.h"
#include <SDL.h>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
ChapterGameConfigRuntime::ChapterGameConfigRuntime(std::filesystem::path directory,std::ostream& log)
    :directory_(std::move(directory)),log_(log){
    if(directory_.empty() || !log_)throw std::invalid_argument("SDL game config requires its real directory and log");
}
ChapterGameConfigRuntime::~ChapterGameConfigRuntime(){if(timer_)SDL_QuitSubSystem(SDL_INIT_TIMER);}
void ChapterGameConfigRuntime::GetTimerCaps(std::uint32_t&,std::uint32_t&,std::uint32_t bytes){
    if(bytes!=8u)throw std::invalid_argument("SDL game timer capabilities size");
    // SDL does not expose WinMM timer-period limits; preserve the caller's values.
}
void ChapterGameConfigRuntime::BeginTimePeriod(std::uint32_t){
    if(timer_)throw std::logic_error("SDL game timer already initialized");
    if(SDL_InitSubSystem(SDL_INIT_TIMER)!=0)throw std::runtime_error(SDL_GetError());
    timer_=true;
}
std::uint32_t ChapterGameConfigRuntime::InitializeLogger(){if(!log_)throw std::runtime_error("SDL game log unavailable");return 1u;}
void ChapterGameConfigRuntime::AppendLog(std::uint32_t logger,std::string_view,std::string_view source,std::uint32_t line){
    if(logger!=1u)throw std::invalid_argument("SDL game config logger identity");
    log_<<"FILE: "<<source<<"\nLINE: "<<line<<"\nINFO: RWCInitializeGlobal success\n";
    if(!log_)throw std::runtime_error("SDL game config logging failed");
}
void ChapterGameConfigRuntime::InitializeDocument(ConfigDocument& document){
    if(document_)throw std::logic_error("SDL game config document already open");
    document.fill(0);parsed_={};loaded_=false;document_=&document;
}
void ChapterGameConfigRuntime::LoadConfig(std::string_view filename,ConfigDocument& document){
    if(document_!=&document || filename!="config.cfg")throw std::invalid_argument("SDL game config document identity");
    loaded_=parsed_.Load(directory_/"config.cfg");
}
std::uint32_t ChapterGameConfigRuntime::FindValue(ConfigDocument& document,std::string_view key){
    if(document_!=&document)throw std::invalid_argument("SDL game config document identity");
    if(!loaded_)return 0;
    const auto& attributes=parsed_.Root().attributes;
    for(std::size_t i=0;i<attributes.size();++i)if(attributes[i].name==key)return static_cast<std::uint32_t>(i+1);
    return 0;
}
std::uint32_t ChapterGameConfigRuntime::ValueToInt(std::uint32_t token,std::uint32_t& value){
    if(!loaded_ || token==0 || token>parsed_.Root().attributes.size())throw std::invalid_argument("SDL game config value identity");
    return parsed_.Root().attributes[token-1].ToInt(value);
}
void ChapterGameConfigRuntime::DestroyDocument(ConfigDocument& document){
    if(document_!=&document)throw std::invalid_argument("SDL game config document identity");
    document.fill(0);parsed_={};loaded_=false;document_=nullptr;
}
}
