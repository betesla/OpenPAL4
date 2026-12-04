#pragma once
#include "core/saves/native_dialog_settings_snapshot.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <stdexcept>

namespace pal4::test {
// Reads the real loaded model. No UI publication, file mutation or parsing clone.
inline void WriteNativeSettingsObservation(NativeDialogSettingsSnapshot& settings,
    const std::filesystem::path& output, bool persistent) {
    std::ofstream out(output);
    out << std::setprecision(std::numeric_limits<float>::max_digits10)
        << "{\"persistent\":" << (persistent?"true":"false") << ",\"options\":[";
    for(unsigned i=0;i<4;++i){if(i)out<<',';out<<settings.State().Word(i*4u);}
    out << "],\"quiz_flags\":[";
    for(unsigned i=0;i<3;++i){if(i)out<<',';out<<settings.State().Word(0x1cu+i*4u);}
    out << "],\"movie_flags\":" << settings.State().Word(0x18u)
        << ",\"picture_unlocked\":" << settings.State().Word(0x28u)
        << ",\"audio\":[" << settings.AudioLevel(0u) << ',' << settings.AudioLevel(1u) << "]}";
    if(!out)throw std::runtime_error("cannot write settings model observation");
}
} // namespace pal4::test
