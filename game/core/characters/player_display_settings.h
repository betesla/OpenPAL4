#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable {
enum class PlayerWindowMode { windowed, fullscreen, borderless };
enum class PlayerSettingsKey { previous, next, decrease, increase, activate, close, tab_previous, tab_next };
struct PlayerDisplayMode {
    int width{},height{};
    friend bool operator==(const PlayerDisplayMode&,const PlayerDisplayMode&)=default;
};
struct PlayerDisplaySettings {
    int width{800},height{600};
    PlayerWindowMode mode{PlayerWindowMode::windowed};
    bool vsync{true};
    std::string monitor; // Stable platform device id; empty retains the current monitor.
    friend bool operator==(const PlayerDisplaySettings&,const PlayerDisplaySettings&)=default;
};
struct PlayerMonitor { std::string id,label; };
struct PlayerSettingOption {
    std::string id,section,label;
    std::vector<std::string> choices;
    int value{};
    bool enabled{true};
    bool wrap{true}; // Numeric ranges clamp; enumerated choices may cycle.
};

// A presentation-only draft. The platform owns supported modes, application,
// rollback and persistence. Taking a request never claims it was applied.
class PlayerSettingsView {
public:
    virtual ~PlayerSettingsView()=default;
    virtual void Show(const PlayerDisplaySettings&,const std::vector<PlayerDisplayMode>&)=0;
    virtual void Configure(std::vector<PlayerMonitor>,std::vector<PlayerSettingOption>)=0;
    virtual std::vector<PlayerSettingOption> Options()const=0;
    virtual void Hide()=0;
    virtual bool Visible()const noexcept=0;
    virtual std::optional<PlayerDisplaySettings> TakeApplyRequest()=0;
    virtual bool TakeClose()=0;
    virtual void SetApplyResult(bool success,std::string_view message)=0;
    virtual void Draw(float elapsed)=0;
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
    virtual void Key(PlayerSettingsKey)=0;
};
}
