#pragma once
#include <cstdint>
#include <functional>
#include <string_view>

namespace pal4 {
struct PlayerManagerObjectState;
class NativeGameDatabase;

// Borrowed native game services. No view, widget identity or renderer crosses
// this boundary. Hint text is UTF-8; coordinates and duration retain the source.
struct NativeSceneHudSkillServices {
    std::uint32_t arena_skills{};
    std::function<void(std::uint32_t)> action;
    std::function<void(std::uint32_t)> marker;
    std::function<void(std::string_view,float,float,float,std::uint32_t,std::uint8_t)> hint;
};

// Reuses MinimapSceneUiSkillAction, real persistent player properties and DB.
// Scene resource/action owners must be fully bound before exposing this action.
class NativeSceneHudSkillAction final {
public:
    NativeSceneHudSkillAction(PlayerManagerObjectState&,const NativeGameDatabase&,
        NativeSceneHudSkillServices);
    NativeSceneHudSkillAction(const NativeSceneHudSkillAction&)=delete;
    NativeSceneHudSkillAction& operator=(const NativeSceneHudSkillAction&)=delete;
    std::uint8_t Activate();
    std::uint8_t PlaceMarker();
private:
    PlayerManagerObjectState& players_;
    const NativeGameDatabase& database_;
    NativeSceneHudSkillServices services_;
    bool dispatching_{};
    std::uint8_t Dispatch(bool marker);
};
}
