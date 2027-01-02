#pragma once

#include <filesystem>
#include <iosfwd>
#include <memory>
#include <string>

namespace pal4::sdl_game {
// One writer per Run(). Sinks must outlive this object and must not be used
// elsewhere until destruction has drained the queue and joined the worker.
class AsyncPlayerLog final {
public:
    AsyncPlayerLog(std::ostream& runtimeSink, std::ostream& uiSink,
                   std::filesystem::path statusPath);
    ~AsyncPlayerLog();
    AsyncPlayerLog(const AsyncPlayerLog&) = delete;
    AsyncPlayerLog& operator=(const AsyncPlayerLog&) = delete;

    std::ostream& Runtime();
    std::ostream& Ui();
    // Only pass serialized values. No game, renderer or UI object crosses threads.
    void PublishStatus(std::string json);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::sdl_game
