#pragma once
#include "mods.h"
#include <array>
#include <optional>
#include <vector>

namespace pal4::mods {
using ScenePoint = std::array<float,3>;
struct SceneClip {
    double at{}, speed{1}, offset{};
    std::string clip;
    bool loop{};
};
struct SceneActor {
    std::string id, model, party, object;
    std::vector<std::array<double,5>> path; // seconds, x,y,z,yaw degrees
    std::vector<SceneClip> clips;
};
struct SceneSpec {
    std::string key, owner, map;
    double duration{};
    bool autoStart{}, absolute{}, loop{}, hidePlayers{};
    std::vector<SceneActor> actors;
    std::vector<std::array<double,7>> camera;
    std::map<std::string,std::string> controls; // operation -> owner-local method
    Json interaction;
    std::string audio; // optional signed, package-local MP3 basename
};
struct ScenePose {
    ScenePoint position{};
    float yaw{};
    std::string clip;
    double time{};
    bool loop{};
    float sample(float clipDuration) const;
};
struct SceneFrame {
    ScenePoint eye{},target{};
    std::vector<ScenePose> actors;
};
struct SceneCommand {
    std::string key, operation;
    std::int32_t value{};
};
class SceneCatalog {
public:
    void add(std::string key,std::string owner,std::string_view text);
    const std::map<std::string,SceneSpec>& all() const { return scenes_; }
    std::optional<SceneCommand> action(std::string_view owner,std::string_view handler,std::int32_t value) const;
private:
    std::map<std::string,SceneSpec> scenes_;
    std::size_t bytes_{};
};

// The clock owns its document. Replacing the active profile cannot change a
// sampled frame halfway through, nor leave borrowed JSON references behind.
class SceneTimeline {
public:
    explicit SceneTimeline(SceneSpec spec,ScenePoint origin={});
    const SceneSpec& spec() const { return spec_; }
    double seconds() const { return seconds_; }
    bool paused() const { return paused_; }
    void seek(double seconds);
    void pause(bool value) { paused_=value; }
    // false after the last frame has been displayed once
    bool advance(double delta);
    SceneFrame frame() const;
private:
    SceneSpec spec_;
    ScenePoint origin_{};
    double seconds_{};
    bool paused_{};
};

// Same-thread delivery only while a chapter has a matching signed action.
// The callback must defer creation/destruction of GPU resources until Tick.
using SceneReceiver = std::function<void(std::string_view,std::string_view,std::int32_t)>;
void BindSceneActions(SceneReceiver receiver);
void SceneAction(std::string_view owner,std::string_view handler,std::int32_t result);
void ValidateScenes(const Json& lock,const Library& library);
}
