#include "async_player_log.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <streambuf>
#include <thread>
#include <utility>

namespace pal4::sdl_game {
namespace fs = std::filesystem;

struct AsyncPlayerLog::Impl {
    // At most one waiting batch and one owned by the writer. If storage is
    // stalled for an entire backlog, apply backpressure rather than losing logs.
    static constexpr std::size_t capacity = 256 * 1024;
    static constexpr std::size_t batchBytes = 8192;
    struct Batch {
        std::string runtime, ui, status;
        std::size_t Size() const { return runtime.size() + ui.size(); }
        bool Ready() const { return Size() >= batchBytes || !status.empty(); }
    };

    // Do not expose a mutable put area to the consumer. endl/flush just end
    // a producer operation: bytes have already been copied by xsputn/overflow.
    struct Buffer final : std::streambuf {
        Impl& owner;
        std::string& channel;
        Buffer(Impl& owner, std::string& channel) : owner(owner), channel(channel) {}
        std::streamsize xsputn(const char* data, std::streamsize n) override {
            if (n > 0) owner.Append(channel, data, static_cast<std::size_t>(n));
            return n;
        }
        int_type overflow(int_type c) override {
            if (!traits_type::eq_int_type(c, traits_type::eof())) {
                const char ch = traits_type::to_char_type(c);
                owner.Append(channel, &ch, 1);
            }
            return traits_type::not_eof(c);
        }
    };

    std::ostream& runtimeSink;
    std::ostream& uiSink;
    const fs::path path;
    std::mutex mutex;
    std::condition_variable work, space;
    Batch pending;
    Buffer runtimeBuffer{*this, pending.runtime}, uiBuffer{*this, pending.ui};
    std::ostream runtime{&runtimeBuffer}, ui{&uiBuffer};
    bool stopping{}, failed{};
    std::thread worker;

    Impl(std::ostream& runtimeFile, std::ostream& uiFile, fs::path statusPath)
        : runtimeSink(runtimeFile), uiSink(uiFile), path(std::move(statusPath)) {
        try {
            worker = std::thread([this] { Run(); });
        } catch (const std::system_error&) {
            // Thread resources can be scarce on handhelds. Preserve output.
            std::fputs("VK log worker unavailable; using synchronous diagnostics\n", stderr);
        }
    }

    ~Impl() {
        if (worker.joinable()) {
            {
                std::lock_guard lock(mutex);
                stopping = true;
            }
            work.notify_one();
            worker.join();
        }
        if (failed) std::fputs("VK diagnostic output incomplete\n", stderr);
    }

    void Append(std::string& channel, const char* data, std::size_t remaining) {
        std::unique_lock lock(mutex);
        while (remaining) {
            space.wait(lock, [this] { return pending.Size() < capacity; });
            const auto count = std::min(remaining, capacity - pending.Size());
            const bool wake = !pending.Size() ||
                (pending.Size() < batchBytes && pending.Size() + count >= batchBytes);
            channel.append(data, count);
            if (wake) work.notify_one();
            data += count;
            remaining -= count;
        }
    }

    void Publish(std::string json) {
        if (!worker.joinable()) {
            WriteStatus(json);
            return;
        }
        {
            std::lock_guard lock(mutex);
            pending.status.swap(json); // Supersede only an unconsumed status snapshot.
        }
        work.notify_one();
    }

    void WriteLog(std::ostream& sink, const std::string& text) noexcept {
        if (text.empty()) return;
        try {
            sink.write(text.data(), static_cast<std::streamsize>(text.size()));
            sink.flush();
            if (!sink) failed = true;
        } catch (...) { failed = true; }
    }

    void WriteStatus(const std::string& json) noexcept {
        try {
            auto temp = path;
            temp += ".tmp";
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                failed = true;
                return;
            }
            out.write(json.data(), static_cast<std::streamsize>(json.size()));
            out.close();
            std::error_code error;
            if (out) {
                fs::rename(temp, path, error);
#ifdef _WIN32
                // Readers without FILE_SHARE_DELETE can briefly prevent replacement.
                for (int i = 0; i < 50 && error; ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    fs::rename(temp, path, error);
                }
#elif defined(__SWITCH__)
                // libnx may reject a rename over an existing SD file. Keep
                // the previous live-control write semantics in that case.
                if (error == std::errc::file_exists) {
                    fs::copy_file(temp, path, fs::copy_options::overwrite_existing, error);
                    if (!error) fs::remove(temp, error);
                }
#endif
            }
            if (!out || error) {
                failed = true;
                fs::remove(temp, error);
            }
        } catch (...) { failed = true; }
    }

    void Run() {
        Batch writing;
        for (;;) {
            {
                std::unique_lock lock(mutex);
                work.wait(lock, [this] { return stopping || pending.Size() || !pending.status.empty(); });
                if (!pending.Size() && pending.status.empty()) return;
                work.wait_for(lock, std::chrono::milliseconds(50),
                              [this] { return stopping || pending.Ready(); });
                std::swap(writing, pending);
            }
            space.notify_all();
            // No filesystem call holds the producer mutex.
            WriteLog(runtimeSink, writing.runtime);
            WriteLog(uiSink, writing.ui);
            if (!writing.status.empty()) WriteStatus(writing.status);
            writing.runtime.clear();
            writing.ui.clear();
            writing.status.clear();
        }
    }
};

AsyncPlayerLog::AsyncPlayerLog(std::ostream& runtime, std::ostream& ui, fs::path path)
    : impl_(std::make_unique<Impl>(runtime, ui, std::move(path))) {}
AsyncPlayerLog::~AsyncPlayerLog() = default;
std::ostream& AsyncPlayerLog::Runtime() {
    return impl_->worker.joinable() ? impl_->runtime : impl_->runtimeSink;
}
std::ostream& AsyncPlayerLog::Ui() {
    return impl_->worker.joinable() ? impl_->ui : impl_->uiSink;
}
void AsyncPlayerLog::PublishStatus(std::string json) { impl_->Publish(std::move(json)); }
} // namespace pal4::sdl_game
