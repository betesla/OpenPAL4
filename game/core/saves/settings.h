#pragma once
#include "core/scripting/script_stack.h"
#include <array>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>

namespace pal4::portable {
struct Settings {
    std::uint32_t movie_flags{};
    bool tutorials_enabled{true};
    std::array<std::uint32_t,3> pal_test_results{};
    // Original GlobalData+0x54: independent of the 128 tutorial seen bits.
    std::array<std::uint32_t,8> help_seen{};
    // Portable default enables the user-requested dialogue audio. Explicit
    // disabled settings remain available for original-PC comparison sessions.
    bool dialogue_voice_enabled{true};
    bool field_battle_music_resume{};
    // An untouched profile follows the current platform. Explicit choices travel
    // with the player settings, including a full-detail override on Android.
    std::optional<bool> reduce_distant_detail_override{};
    bool ReduceDistantDetail() const {
#ifdef __ANDROID__
        return reduce_distant_detail_override.value_or(true);
#else
        return reduce_distant_detail_override.value_or(false);
#endif
    }
    bool HelpSeen(std::uint32_t id) const;
    bool operator==(const Settings&) const=default;
};
std::array<std::uint8_t,64> EncodeSettings(const Settings& settings);
Settings DecodeSettings(std::span<const std::uint8_t> bytes);
class ISettingsStore {
public:
    virtual ~ISettingsStore()=default;
    virtual Settings Load()=0;
    virtual void Save(const Settings& settings)=0;
};
// One owner/game thread writes this file. A committed file is replaced only
// after the complete temporary payload has been flushed and closed.
class FileSettingsStore final:public ISettingsStore {
public:
    explicit FileSettingsStore(std::filesystem::path path):path_(std::move(path)) {}
    Settings Load() override;
    void Save(const Settings& settings) override;
private:
    std::filesystem::path path_;
};
class SettingsServices final:public IScriptContextServices {
public:
    SettingsServices(IScriptContextServices& next,Settings& state,ISettingsStore& store,
        std::function<void(std::uint32_t)> save_movie_flags={},std::function<void()> increment_round={})
        :next_(next),state_(state),store_(store),save_movie_flags_(std::move(save_movie_flags)),
         increment_round_(std::move(increment_round)) {}
    void OnCall(const ScriptRequest& request) override {next_.OnCall(request);}
    ScriptResponse Invoke(const ScriptRequest& request) override;
    void SaveTutorial(std::uint32_t key);
    void SetTutorialsEnabled(bool enabled);
    void SetDialogueVoiceEnabled(bool enabled);
    // Returns true only when a previously unread valid bit was committed.
    bool MarkHelpSeen(std::uint32_t id);
    unsigned Writes() const {return writes_;}
private:
    IScriptContextServices& next_;
    Settings& state_;
    ISettingsStore& store_;
    std::function<void(std::uint32_t)> save_movie_flags_;
    std::function<void()> increment_round_;
    unsigned writes_{};
};
} // namespace pal4::portable
