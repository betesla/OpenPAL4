#pragma once
#include <windows.h>
#include <filesystem>
#include <stdexcept>

namespace pal4::rmlui::test {
// Explicit opt-in filesystem fixture, shared by the two real save UI drivers.
// It only restores the private slot that the launcher made read-only.
inline void RestorePrivateSaveSlotForRetry(const std::filesystem::path& output) {
    if(!GetEnvironmentVariableW(L"PAL4_RMLUI_SMOKE_SAVE_OPEN_FAILURE",nullptr,0))
        throw std::logic_error("save rejection fixture is not enabled");
    const auto path=output.parent_path()/"save/0.dat";
    const auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES||!(attributes&FILE_ATTRIBUTE_READONLY))
        throw std::runtime_error("save rejection requires actual private read-only file");
    const auto restored=attributes&~FILE_ATTRIBUTE_READONLY;
    if(!SetFileAttributesW(path.c_str(),restored?restored:FILE_ATTRIBUTE_NORMAL))
        throw std::runtime_error("cannot restore private slot for ordinary retry");
}
}
