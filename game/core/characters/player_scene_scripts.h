#pragma once
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
namespace pal4::portable {
class PlayerRoster;
class PlayerActions;
class PlayerWalks;
struct ArenaResources;
struct PlayerSceneGeometry {
    std::function<void(std::uint32_t,bool)> bind;
    std::function<bool(std::uint32_t)> registered;
};
// Scene-scoped borrower of the actual roster/resources and its shared motion
// owners. Close before replacing arena/actions/walks. Graphics may be retired
// and resumed while this borrower lives. Terminal Close after complete graphics
// retirement validates the real camera cleanup and clears remaining CPU binds.
class PlayerSceneScripts final {
public:
    PlayerSceneScripts(PlayerRoster&,PlayerActions&,PlayerWalks&,const ArenaResources&,PlayerSceneGeometry);
    ~PlayerSceneScripts();
    PlayerSceneScripts(const PlayerSceneScripts&)=delete;
    PlayerSceneScripts& operator=(const PlayerSceneScripts&)=delete;
    bool SetVisible(std::int32_t index,bool visible);
    bool SetCurrentVisible(bool visible);
    void ValidateDraw(std::uint32_t player)const;
    void WriteReport(std::ostream&)const;
    void Close();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
