#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace pal4::portable {
// Copies of diagnostic JSON only: the worker never reads live game objects.
// At most one pending sample is retained; an active write finishes first.
class AsyncDiagnostics final {
public:
    AsyncDiagnostics();
    ~AsyncDiagnostics(); // Drains the last pending sample at shutdown.
    AsyncDiagnostics(const AsyncDiagnostics&)=delete;
    AsyncDiagnostics& operator=(const AsyncDiagnostics&)=delete;
    bool Ready() const {return worker_.joinable();}
    bool Submit(std::string directory,std::string status,std::string performance);
    unsigned Failures() const {return failures_.load();}
private:
    struct Sample {std::string directory,status,performance;};
    void Run();
    std::mutex mutex_;std::condition_variable ready_;
    std::optional<Sample> pending_;bool stopping_{};
    std::atomic<unsigned> failures_{};std::thread worker_;
};
}
