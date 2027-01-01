#pragma once
#include "core/scripting/script_stack.h"
#include <optional>
#include "media/audio/sound_asset.h"

namespace pal4::portable {
enum class SoundCommandKind {play,stop,pause,resume};
struct SoundCommand {
    SoundCommandKind kind{};
    std::uint64_t generation{};
    std::uint32_t handle{};
    std::string member;
    std::int32_t loops{}; // 原Miles次数：0无限，正数为总播放次数。
    std::vector<std::uint8_t> bytes;
};
class SoundServices final:public IScriptContextServices {
public:
    SoundServices(IScriptContextServices& next,std::uint64_t generation,SoundReader read);
    ~SoundServices();
    void OnCall(const ScriptRequest& request) override;
    ScriptResponse Invoke(const ScriptRequest& request) override;
    std::uint32_t PlayUiSound(std::string_view name,std::uint32_t repeats);
    std::uint32_t PlayNamedSound(std::string_view wav_name,std::int32_t repeats);
    // Original 5DFB10 voice uses an ordinary one-shot sample, independent of
    // music and ScriptSound2d's current handle. Empty/missing data returns zero.
    std::uint32_t PlayDialogueVoice(std::string_view original_path);
    // Per-session multiplier. Music, ordinary effects and persisted mixer
    // settings are independent; the platform polls it for live voice samples.
    void SetDialogueGain(float gain);
    float DialogueGain() const noexcept;
    bool IsDialogueSample(std::uint32_t handle) const noexcept;
    // Original effect617B00/658E90 uses a detached ordinary sample, not BGM.
    std::uint32_t PlayEffectSample(std::string_view original_path,bool once);
    bool SampleExists(std::uint32_t handle)const;
    // Preserve synchronous original stop semantics while a platform start is
    // queued/prepared. The report still distinguishes those phases from playing.
    bool SamplePlaying(std::uint32_t handle)const;
    void StopSample(std::uint32_t handle);
    void PauseSample(std::uint32_t handle);
    void ResumeSample(std::uint32_t handle);
    std::optional<SoundCommand> TakeCommand();
    bool Event(std::uint64_t generation,std::uint32_t handle,std::string_view event,std::string_view error={});
    void WriteReport(std::ostream& output) const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
