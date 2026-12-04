#pragma once
#include <cstdint>
#include <string_view>

namespace pal4 {
// Ordinary control feedback; no widget, audio device or platform object crosses
// this boundary. Game audio owns file resolution and the shared playback gate.
enum class SoundEvent : std::uint8_t { Clicked, ClickDenied, SelectionChanged };
constexpr std::string_view DefaultUiSoundFile(SoundEvent event) noexcept {
    switch(event) {
    case SoundEvent::Clicked:return "wa01.wav";
    case SoundEvent::ClickDenied:return "wa05.wav";
    case SoundEvent::SelectionChanged:return "wa02.wav";
    }
    return {};
}
enum class ControlFeedbackPolicy : std::uint8_t { normal, silent, denied_as_click };
}
