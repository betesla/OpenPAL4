#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>

namespace pal4::portable {class RenderBackend;}
namespace pal4::sdl_game {
// Owns the original CombatOver.PNG through the application's renderer.
// Load and Release require the application's idle resource boundary.
class ChapterGameOverImage final {
public:
    ChapterGameOverImage(std::filesystem::path game_data,portable::RenderBackend&);
    ~ChapterGameOverImage();
    ChapterGameOverImage(const ChapterGameOverImage&)=delete;
    ChapterGameOverImage& operator=(const ChapterGameOverImage&)=delete;
    void OpenPackage();
    void Load();
    void ClosePackage();
    void Release();
    // Select the full-screen parallel camera before beginning the render frame.
    void PrepareFrame();
    void Draw(std::uint32_t frame,std::uint32_t width,std::uint32_t height,std::uint8_t alpha);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
