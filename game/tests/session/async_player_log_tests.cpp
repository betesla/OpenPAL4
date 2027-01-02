#include "app/sdl/async_player_log.h"
#include "app/sdl/buffered_player_diagnostics.h"
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using pal4::sdl_game::AsyncPlayerLog;

void Check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct TempDir {
    fs::path path = fs::temp_directory_path() / ("pal4-async-log-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempDir() { Check(fs::create_directory(path), "temporary directory collision"); }
    ~TempDir() { std::error_code ignored; fs::remove_all(path, ignored); }
};
std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
#ifdef _WIN32
    // The CRT does not open with FILE_SHARE_DELETE. A racing rename can
    // return a sharing violation, not a missing or truncated file. Retry
    // that case only; ENOENT and successful short reads still fail the test.
    for (int attempt = 0; !in && errno == EACCES && attempt < 10; ++attempt) {
        std::this_thread::sleep_for(1ms);
        in.open(path, std::ios::binary);
    }
#endif
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
bool WaitForStatus(const fs::path& path, const std::string& expected) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (Read(path) == expected) return true;
        std::this_thread::sleep_for(1ms);
    }
    return false;
}

class BlockingBuffer : public std::stringbuf {
    std::mutex mutex_;
    std::condition_variable cv_;
    bool entered_{}, released_{};
    void Wait() {
        std::unique_lock lock(mutex_);
        entered_ = true;
        cv_.notify_all();
        cv_.wait(lock, [&]{ return released_; });
    }
protected:
    std::streamsize xsputn(const char* data, std::streamsize size) override {
        Wait(); return std::stringbuf::xsputn(data, size);
    }
    int_type overflow(int_type value) override {
        Wait(); return std::stringbuf::overflow(value);
    }
public:
    bool WaitEntered() {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, 5s, [&]{ return entered_; });
    }
    void Release() { std::lock_guard lock(mutex_); released_ = true; cv_.notify_all(); }
};

void NonBlockingSubmit() {
    TempDir dir;
    BlockingBuffer buffer;
    std::ostream runtime(&buffer);
    std::ostringstream ui;
    AsyncPlayerLog log(runtime, ui, dir.path / "status.json");
    auto first = std::async(std::launch::async, [&] { log.Runtime() << "first" << std::endl; });
    const bool entered = buffer.WaitEntered();
    const bool firstCompleted = first.wait_for(2s) == std::future_status::ready;
    if (!entered || !firstCompleted) {
        buffer.Release();
        first.get();
        throw std::runtime_error("initial write blocked or worker did not enter sink");
    }
    first.get();
    auto submit = std::async(std::launch::async, [&] {
        log.Runtime() << "second" << std::endl;
        log.Ui() << "ui" << std::endl;
        log.PublishStatus("{\"value\":1}");
    });
    const bool completed = submit.wait_for(2s) == std::future_status::ready;
    buffer.Release();
    submit.get();
    Check(completed, "logging or endl blocked on sink I/O");
}

void DrainAndStatus() {
    TempDir dir;
    const auto status = dir.path / "status.json";
    std::ostringstream runtime, ui;
    const std::string first = "{\"sequence\":1}";
    const std::string latest = "{\"sequence\":3}";
    try {
        AsyncPlayerLog log(runtime, ui, status);
        log.Runtime() << "runtime-first" << std::endl;
        log.Ui() << "ui-first" << std::endl;
        log.PublishStatus(first);
        Check(WaitForStatus(status, first), "status not visible during session");
        log.PublishStatus("{\"sequence\":2}");
        log.PublishStatus(latest);
        Check(WaitForStatus(status, latest), "latest status not visible during session");
        log.Runtime() << "runtime-tail";
        log.Ui() << "ui-tail";
        throw 42;
    } catch (int value) { Check(value == 42, "wrong exception"); }
    Check(runtime.str() == "runtime-first\nruntime-tail", "runtime drain or order");
    Check(ui.str() == "ui-first\nui-tail", "UI drain or order");
    Check(Read(status) == latest, "latest status lost on unwind");
}

void LongOrderedOutput() {
    TempDir dir;
    std::ostringstream runtime, ui;
    std::string expected;
    {
        AsyncPlayerLog log(runtime, ui, dir.path / "status.json");
        // ChapterHost retains its ofstream type, but the shared player binds
        // its ostream interface to the worker for the lifetime of the host.
        std::ofstream trace;
        static_cast<std::ostream&>(trace).rdbuf(log.Runtime().rdbuf());
        for (int i = 0; i < 1500; ++i) {
            const std::string part = std::to_string(i) + ":" + std::string(500, char('a' + i % 26)) + "\n";
            expected += part;
            trace << part;
        }
    }
    Check(expected.size() > 512 * 1024, "test payload too small");
    Check(runtime.str() == expected, "large output dropped or reordered");
}

void AtomicStatusReplacement() {
    TempDir dir;
    const auto status = dir.path / "status.json";
    std::ostringstream runtime, ui;
    const std::string a = "{\"data\":\"" + std::string(32768, 'a') + "\"}";
    const std::string b = "{\"data\":\"" + std::string(32768, 'b') + "\"}";
    AsyncPlayerLog log(runtime, ui, status);
    log.PublishStatus(a);
    Check(WaitForStatus(status, a), "initial status not visible");
    std::atomic<bool> done{false}, invalid{false};
    std::promise<void> started;
    auto ready = started.get_future();
    std::thread reader([&] {
        if (Read(status) != a) invalid = true;
        started.set_value();
        while (!done.load()) {
            const auto value = Read(status);
            if (value != a && value != b) invalid = true;
            std::this_thread::yield();
        }
    });
    ready.wait();
    for (int i = 0; i < 80; ++i) log.PublishStatus(i % 2 ? a : b);
    log.PublishStatus(b);
    const bool observed = WaitForStatus(status, b);
    done = true;
    reader.join();
    Check(observed, "replacement status not visible");
    Check(!invalid, "status reader observed missing or partial JSON");
}

void DeferredSwitchSession() {
    using namespace pal4::portable;
    TempDir dir;
    const auto base = dir.path.string();
    std::ostringstream runtime, ui;
    const std::string block(BufferedPlayerDiagnostics::logBytes + 1, 's');
    {
        AsyncPlayerLog log(runtime, ui, dir.path / "status.json");
        SessionProbeFiles snapshots;
        std::ofstream trace;
        static_cast<std::ostream&>(trace).rdbuf(log.Runtime().rdbuf());
        trace << "startup\n";
        {
            BufferedPlayerDiagnostics deferred(snapshots, base, trace, true);
            trace << block << std::endl;
            snapshots.Record(base, "probe.json", [](std::ostream& out) { out << "{}"; });
            log.PublishStatus("{\"done\":true}");
        }
        trace << "shutdown\n";
    }
    const auto bytes = runtime.str();
    Check(bytes.starts_with("startup\n" + block + "\nsession diagnostics snapshots=1 files=1") &&
          bytes.ends_with("shutdown\n"), "deferred trace did not drain to the worker");
    Check(Read(dir.path / "probe.json") == "{}" && Read(dir.path / "status.json") == "{\"done\":true}",
          "Switch final status or probe missing");
}

class FailingBuffer : public std::streambuf {
    std::streamsize xsputn(const char*, std::streamsize) override { throw std::runtime_error("sink failed"); }
    int_type overflow(int_type) override { throw std::runtime_error("sink failed"); }
};
void SinkFailureIsolation() {
    TempDir dir;
    FailingBuffer bad;
    std::ostream runtime(&bad);
    runtime.exceptions(std::ios::badbit | std::ios::failbit);
    std::ostringstream ui;
    {
        AsyncPlayerLog log(runtime, ui, dir.path / "status.json");
        log.Runtime() << "will fail" << std::endl;
        log.Ui() << "survives" << std::endl;
        log.PublishStatus("{\"ok\":true}");
    }
    Check(ui.str() == "survives\n", "failed runtime sink suppressed UI output");
    Check(Read(dir.path / "status.json") == "{\"ok\":true}", "failed sink suppressed status");
}
}

int main() {
    try {
        NonBlockingSubmit();
        DrainAndStatus();
        LongOrderedOutput();
        AtomicStatusReplacement();
        DeferredSwitchSession();
        SinkFailureIsolation();
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    std::cout << "PASS async diagnostics submission, drain, status and failure isolation\n";
}
