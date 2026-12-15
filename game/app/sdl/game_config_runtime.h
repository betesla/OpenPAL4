#pragma once
#include "core/resources/binary_xml_config.h"
#include "core/resources/game_config_initializer.h"
#include <filesystem>
#include <iosfwd>

namespace pal4::sdl_game {
// SDL owns its monotonic timer rather than WinMM's global timer period. The
// runtime retains an SDL timer subsystem reference until its own destruction.
class ChapterGameConfigRuntime final : public IGameConfigRuntime {
public:
    ChapterGameConfigRuntime(std::filesystem::path config_directory,std::ostream& log);
    ~ChapterGameConfigRuntime() override;
    ChapterGameConfigRuntime(const ChapterGameConfigRuntime&)=delete;
    ChapterGameConfigRuntime& operator=(const ChapterGameConfigRuntime&)=delete;
    void GetTimerCaps(std::uint32_t&,std::uint32_t&,std::uint32_t) override;
    void BeginTimePeriod(std::uint32_t) override;
    std::uint32_t InitializeLogger() override;
    void AppendLog(std::uint32_t,std::string_view,std::string_view,std::uint32_t) override;
    void InitializeDocument(ConfigDocument&) override;
    void LoadConfig(std::string_view,ConfigDocument&) override;
    std::uint32_t FindValue(ConfigDocument&,std::string_view) override;
    std::uint32_t ValueToInt(std::uint32_t,std::uint32_t&) override;
    void DestroyDocument(ConfigDocument&) override;
private:
    std::filesystem::path directory_;std::ostream& log_;BinaryXmlConfig parsed_;
    ConfigDocument* document_{};bool loaded_{},timer_{};
};
}
