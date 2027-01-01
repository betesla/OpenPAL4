#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::presentation {
struct Line {
    std::string quest,speaker,language,id,text;
    std::uint64_t generation{},operation{};
};
struct Voice {
    std::string owner,quest,speaker,language,id,text,asset;
    int priority{};
};
struct ActiveVoice {
    std::uint64_t generation{},operation{};
    std::string owner,asset;
};
class Speech {
public:
    using Start=std::function<bool(const ActiveVoice&)>;
    using Stop=std::function<void(const ActiveVoice&)>;
    void Add(Voice);
    std::optional<Voice> Resolve(const Line&) const;
    // Repeated presentation/layout/fast-forward of this line is not a replay.
    bool Speak(const Line&,const Start&,const Stop&);
    bool Complete(std::uint64_t generation,std::uint64_t operation);
    void Cancel(const Stop&);
    const std::optional<ActiveVoice>& Active() const noexcept {return active_;}
private:
    std::vector<Voice> voices_;
    std::optional<ActiveVoice> active_;
    std::uint64_t generation_{},operation_{};
};

enum class Decoder {hardware,software,unavailable};
struct Clip {
    std::string codec;
    std::uint64_t bytes{};
    bool requireHardware{};
};
struct Capabilities {
    std::vector<std::string> hardware,software;
    std::uint64_t maxStreamBytes{};
};
struct PlaybackPlan {
    Decoder decoder{};
    std::string reason;
};
PlaybackPlan ChooseDecoder(const Clip&,const Capabilities&);
// Same bounded read contract for archive members, local files and platform
// providers. A 64-bit seek never requires materializing a whole video.
class StreamWindow {
public:
    using ReadAt=std::function<std::size_t(std::uint64_t,std::span<std::uint8_t>)>;
    StreamWindow(std::uint64_t size,ReadAt);
    bool Seek(std::uint64_t position) noexcept;
    std::size_t Read(std::span<std::uint8_t>);
    std::uint64_t Position() const noexcept {return position_;}
    void Cancel() noexcept {cancelled_=true;}
private:
    std::uint64_t size_{},position_{};
    ReadAt read_;
    bool cancelled_{};
};

enum class End {completed,skipped,failed,cancelled};
struct MovieReceipt {
    std::uint64_t generation{},operation{};
    End end{};
    std::string detail;
};
enum class Sync {present,wait,drop};
class Playback {
public:
    bool Begin(std::uint64_t generation,std::uint64_t operation);
    bool Started(std::uint64_t generation,std::uint64_t operation);
    std::optional<MovieReceipt> Finish(std::uint64_t generation,std::uint64_t operation,End,std::string detail={});
    bool Active() const noexcept {return active_;}
    Sync Synchronize(double pictureSeconds,double audioSeconds) const;
private:
    std::uint64_t generation_{},operation_{};
    bool active_{},started_{};
};
} // namespace pal4::presentation
