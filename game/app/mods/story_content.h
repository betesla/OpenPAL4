#pragma once
#include <string_view>
#include <nlohmann/json.hpp>
namespace pal4::portable { struct ChapterHost; }
namespace pal4::mods {
void EnterStoryRoom(portable::ChapterHost&,std::string_view owner,std::string_view key);
void LeaveStoryRoom(portable::ChapterHost&,std::string_view owner) noexcept;
void PlayStoryCue(portable::ChapterHost&,std::string_view owner,const nlohmann::json&);
bool StoryCueBusy(portable::ChapterHost&,std::string_view owner);
int BindStoryEnemy(portable::ChapterHost&,std::string_view owner,std::string_view key,bool gameOver=false);
void UnbindStoryEnemy(portable::ChapterHost&,std::string_view owner) noexcept;
}
