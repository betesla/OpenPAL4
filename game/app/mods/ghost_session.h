#pragma once
#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pal4::portable { struct ChapterHost; class DrawOverlayView; }
namespace pal4::mods {
struct GhostView { std::string name; std::array<float,3> position{}; float yaw{}; };
struct GhostChat { std::string name,text; };
struct GhostLocal { std::string phase="hidden",map; std::array<float,3> position{}; float yaw{}; };
// Presentation receives plain text only. It must clear its own previous frame
// whenever ghosts is empty, and never pass remote data to scripts or saves.
using GhostPresent=std::function<void(const std::vector<GhostView>&,const std::vector<GhostChat>&)>;
class GhostSession {
public:
    // Caller must establish both conditions using the active signed lock and
    // explicit local player action. False means no reads, writes or network.
    GhostSession(std::filesystem::path privateDirectory, std::string nonce,
                 bool signedNetworkGranted, bool playerEnabled, GhostPresent);
    ~GhostSession();
    GhostSession(const GhostSession&)=delete;
    GhostSession& operator=(const GhostSession&)=delete;
    void Tick(const GhostLocal&);
    // Call each UI frame with a persistent overlay batch. worldVisible must
    // be false during combat, dialogue, cutscenes, loading and transitions.
    void Tick(portable::ChapterHost&,portable::DrawOverlayView&,bool worldVisible);
    void Close();
private:
    struct State; std::unique_ptr<State> state_;
};
}
