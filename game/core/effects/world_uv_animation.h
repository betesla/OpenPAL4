#pragma once
#include "core/effects/uv_animation.h"
#include <array>
#include <functional>
#include <optional>
#include <iosfwd>
namespace pal4::portable {
struct ArenaResources;
class ArenaSource;
struct WorldUvLayer {std::string_view kind;const Scene* mesh;};
using WorldUvDataReader=std::function<std::optional<std::vector<std::uint8_t>>(std::string_view)>;
using WorldUvAppearanceProvider=std::function<std::vector<DrawAppearance>(std::string_view)>;
using WorldUvAnimationState=std::array<std::optional<UvAnimationPlaybackState>,6>;
// Gameplay resource owner. Updates consume explicit simulation deltas; drawing
// reads applied matrices. No native rendering/context API enters this interface.
class WorldUvAnimations final:public std::enable_shared_from_this<WorldUvAnimations> {
public:
    WorldUvAnimations(const ArenaResources&,ArenaSource&);
    WorldUvAnimations(const Scene&,std::span<const WorldUvLayer>,const WorldUvDataReader&);
    ~WorldUvAnimations();
    WorldUvAnimations(const WorldUvAnimations&)=delete;
    WorldUvAnimations& operator=(const WorldUvAnimations&)=delete;
    void Advance(float elapsed);
    std::vector<DrawAppearance> Appearance(std::string_view kind)const;
    WorldUvAppearanceProvider Provider();
    WorldUvAnimationState Capture()const;
    void Suspend();
    void Resume();
    bool Suspended()const;
    // Original GameWorld +48 readiness word; read only while the owner is
    // neither updating nor failed. Suspension retires the backing resources.
    bool ReadyForRender()const;
    // Diagnostic snapshot of the actual applied state; never advances playback.
    void WriteReport(std::ostream&)const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
