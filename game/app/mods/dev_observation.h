#pragma once
#include "dev_frame.h"
#include <nlohmann/json.hpp>

namespace pal4::mods::preview {
nlohmann::json ReadScene(const portable::ChapterHost&,bool ready);
nlohmann::json ReadVisual(const portable::ChapterHost&,const sdl_game::ModUi&,Rml::Context&,int width,int height);
}
