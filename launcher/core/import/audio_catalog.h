#pragma once
#include <cstdint>
#include <string_view>

namespace pal4::launcher::audio_cpk {
// Not members of the 85 publisher archives. These two are reproducible from
// the loose Steam files (see tools/portable/package_sound.py).
enum class Kind { Sound, Music };
inline constexpr std::string_view ArchiveName(Kind kind) {
    return kind == Kind::Music ? "Music.cpk" : "PALSound.cpk";
}
inline constexpr std::string_view ExpectedDigest(Kind kind) {
    return kind == Kind::Music ? "888c8c8678a6438ff4daddcb045e4fa1981fe53b51b89322dc60b77ccf00a885"
                               : "8960f056ed56408b90f07fd00fce6bd56bc20d315a651c084e4f2b19ecedf2f6";
}
inline constexpr std::uint32_t ArchiveSize(Kind kind) {
    return kind == Kind::Music ? 266896702u : 640517551u;
}
inline constexpr std::uint32_t MemberCount(Kind kind) {
    return kind == Kind::Music ? 73u : 7101u;
}
} // namespace pal4::launcher::audio_cpk
