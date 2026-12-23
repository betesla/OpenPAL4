#pragma once
#include "launcher/core/update_manifest.h"
#include "launcher/core/data_import.h"
#include <atomic>
#include <memory>

namespace pal4::sdl_game::windows {
struct Result {
    pal4::launcher::UpdateManifest manifest;
    std::filesystem::path staged;
    bool available{};
};
struct Worker {
    std::atomic<bool> finished{}, cancelled{};
    std::atomic<std::uint64_t> done{};
    Result result;
    pal4::launcher::DataImportResult imported;
    std::string error;
};

std::wstring Wide(std::string_view text);
std::shared_ptr<Worker> CheckAsync();
std::shared_ptr<Worker> DownloadAsync(const pal4::launcher::UpdateManifest &manifest);
std::shared_ptr<Worker> ImportAsync(std::filesystem::path package, std::filesystem::path save,
                                    bool overwrite);
} // namespace pal4::sdl_game::windows
