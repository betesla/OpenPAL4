#pragma once
#include <nlohmann/json.hpp>
#include <array>
#include <span>
#include <string>

union SDL_Event;
namespace pal4::portable {struct ChapterHost;struct CombatBoundModelView;}
namespace pal4::mods::actors {
using Json=nlohmann::json;
using Host=portable::ChapterHost;
using Point=std::array<float,3>;
using Transform=std::array<float,16>;
void tick(Host&);
void reset();
Json snapshot(Host&);
Json sample(Host&,const Json& requests);
void combat(Host&,std::span<const portable::CombatBoundModelView>);
void publish(Host&,const std::string& owner,const std::string& role,const std::string& model,
             Point position,std::span<const Transform> worldBones);
void lease(Host&,const std::string& owner,const Json& handles);
void release(const std::string& owner);
std::string action(const SDL_Event&,const Json& bindings,int width,int height);
bool viewport(Host&,const std::string& owner,const Json& request);
}
