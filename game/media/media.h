#pragma once
#include "core/scripting/script_stack.h"
#include <deque>
#include <functional>

namespace pal4::portable {
enum class MediaKind {pause_music,resume_music,movie,play_music,stop_music};
struct MusicBookmark {
    std::string member;
    std::uint32_t position_ms{};
};
struct MusicPlayback {
    std::string member;
    bool loop{},on_script_finish{};
    float fade_in_seconds{},fade_out_seconds{};
    std::uint32_t restore_fade_bits{};
    std::uint32_t start_ms{};
};
struct MediaCommand {
    std::uint64_t generation{},id{};
    MediaKind kind{};
    // Fire-and-forget music controls have no suspended script token to resume.
    bool requires_completion{true};
    std::string movie;
    MusicPlayback music;
    std::uint64_t target_music_operation{};
    std::uint32_t music_stop_mode{},music_stop_threshold_bits{};
    float music_stop_seconds{};
};
struct MediaCompletion {ScriptToken token;MediaKind kind;std::string error;};
// Platform playback is asynchronous. IDs distinguish separate operations;
// generation distinguishes game restarts, even when script tokens repeat.
class MediaServices final:public IScriptContextServices {
public:
    MediaServices(IScriptContextServices& next,std::uint64_t generation);
    void OnCall(const ScriptRequest& request) override {next_.OnCall(request);}
    ScriptResponse Invoke(const ScriptRequest& request) override;
    // Original5CCAE0 clears BGM state before the separate PALSound UI sample.
    void ResetForSaveLoad();
    // Runs the original scene initializer against the live script globals.
    void RestoreSceneMusic(std::string_view world,std::string_view scene, ScriptGlobals& globals,
        std::span<const std::uint8_t> music_csb,const MusicBookmark& resume={});
    void StartCombatMusic(std::string_view world,std::string_view scene, ScriptGlobals& globals,
        std::span<const std::uint8_t> music_csb);
    void PlaySpecialMusic(std::string_view track,float fade_seconds,bool restore);
    void CompleteBackgroundMusic(std::uint64_t generation,std::uint64_t id,bool success);
    using ReadMusicPosition=std::function<MusicBookmark()>;
    // Older mixers may capture an encounter bookmark but lack the precise
    // remaining-time transport needed by script music stop mode 1.
    void BindMusicStopTransport(const void* owner,ReadMusicPosition read={},bool supports_stop=true);
    MusicBookmark CaptureFieldMusic() const;
    void UnbindMusicStopTransport(const void* owner) noexcept;
    bool MusicStopTransportAvailable() const {return music_stop_transport_owner_ && supports_stop_;}
    std::optional<MediaCommand> TakeCommand();
    std::optional<MediaCompletion> Complete(std::uint64_t generation,std::uint64_t id,bool success,std::string error={});
    std::optional<MediaCompletion> SkipMovie(std::uint64_t generation,std::uint64_t id);
    void MusicTrackFinished(std::uint64_t generation,std::uint64_t operation);
    void Cancel();
    bool Waiting() const {return pending_.has_value();}
    bool MusicPaused() const {return music_paused_;}
    unsigned MoviesCompleted() const {return movies_completed_;}
    unsigned MoviesSkipped() const {return movies_skipped_;}
    unsigned MusicStarted() const {return music_started_;}
    std::uint64_t MusicOperation() const {return music_operation_;}
    std::string_view MusicTrack() const;
    std::uint64_t Generation() const {return generation_;}
private:
    void QueueBackgroundMusic(MusicPlayback playback);
    void InitializeMusic(std::string_view world,std::string_view scene,ScriptGlobals& globals,
        std::span<const std::uint8_t> music_csb,bool combat);
    std::optional<MediaCompletion> Finish(std::uint64_t generation,std::uint64_t id,bool success,std::string error,bool skipped);
    struct MusicState;
    struct Pending {MediaCommand command;ScriptToken token;bool dispatched{};std::shared_ptr<MusicState> music;};
    IScriptContextServices& next_;
    const std::uint64_t generation_;
    std::uint64_t next_id_{};
    std::deque<MediaCommand> commands_;
    ReadMusicPosition read_music_position_;
    const void* music_stop_transport_owner_{};
    std::optional<Pending> pending_;
    bool music_paused_{},supports_stop_{};
    unsigned movies_completed_{},movies_skipped_{};
    unsigned music_started_{};
    std::uint64_t music_operation_{};
    std::shared_ptr<MusicState> music_;
};
} // namespace pal4::portable
