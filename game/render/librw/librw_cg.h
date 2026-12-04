#pragma once
#include "core/session/cg.h"
#include <filesystem>
#include <functional>
#include <memory>

namespace pal4::graphics {
std::unique_ptr<portable::IChapterCg> CreateLibrwChapterCg(std::filesystem::path game_data);
std::unique_ptr<portable::IChapterCg> CreateLibrwChapterCg(std::function<std::filesystem::path()> game_data);
}
