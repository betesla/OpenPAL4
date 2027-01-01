#pragma once
#include "clock.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::presentation {
enum class Context {scene,combat,dialogue,story,movie,flight,menu,chat,editor};
enum class Gesture {tap,hold};
enum class Phase {trigger,begin,end,cancel};

struct Binding {
    Context context{};
    std::string control,action,owner;
    Gesture gesture{};
    bool rebindable{true};
};
struct Action {
    std::string owner,action;
    Phase phase{};
};
struct Dispatch {
    bool consumed{};
    std::vector<Action> actions;
    std::vector<Binding> conflicts;
};
struct Profile {
    std::vector<Binding> bindings;
    std::vector<std::string> fonts;
    unsigned holdMs{400};
    float textRate{1.f},dialogueGain{1.f},combatRate{1.f};
    bool includeHud{true};
    ClockPolicy clock;
    float yawRate{1.f},pitchRate{1.f};
    bool invertPitch{},invertWheel{},pauseOnBlur{true};
    std::string owner;
};
// The host supplies owner from the verified package, not a save or text field.
Profile ReadProfile(std::string_view source,std::string_view owner="demo.presentation");

struct Deltas {
    double simulation{},combat{},story{},typewriter{},audio{},ui{},network{};
};
class Services final {
public:
    explicit Services(Profile);
    void Bind(Binding);
    std::vector<Binding> Occupants(Context,std::string_view control) const;
    // Rebind just one command in the requested context. Fixed commands must
    // be resolved by selecting a provider before this profile is installed.
    bool Rebind(Context,std::string_view owner,std::string_view action,std::string control);
    Dispatch Input(Context,std::string_view control,bool down,std::uint64_t ms,bool repeat=false);
    Dispatch Tick(Context,std::uint64_t ms);
    Dispatch Focus(bool focused);
    Dispatch Cancel();
    void Pause(bool paused) noexcept;
    bool Step() noexcept;
    Deltas Advance(double elapsed);
    void SetDialogueGain(float gain);
    void MuteDialogue(bool value) noexcept {muted_=value;}
    float DialogueGain() const noexcept {return !Blurred() && !muted_?profile_.dialogueGain:0.f;}
    bool Blurred() const noexcept {return profile_.pauseOnBlur && !focused_;}
    void Camera(Context,float& yaw,float& pitch,int& wheel) const noexcept;
    float TextRate() const noexcept {return profile_.textRate;}
    bool Focused() const noexcept {return focused_;}
    bool Paused() const noexcept {return paused_;}
    const Profile& Settings() const noexcept {return profile_;}
private:
    struct Press {
        std::uint64_t start{};
        std::vector<Binding> commands;
        bool held{},blocked{};
    };
    Profile profile_;
    std::map<std::string,Press,std::less<>> pressed_;
    std::set<std::string,std::less<>> suppressed_;
    Context context_{Context::scene};
    bool focused_{true},paused_{},step_{},muted_{},fast_{};
    void Switch(Context,Dispatch&);
    void Stop(const std::string&,const Press&,Dispatch&);
    void Emit(const Binding&,Phase,Dispatch&);
    void Hold(Press&,std::uint64_t,Dispatch&);
};
} // namespace pal4::presentation
