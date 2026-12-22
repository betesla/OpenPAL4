#include "switch_update.h"
#include "https_trust.h"
#include "core/launcher/update_manifest.h"
#include "core/launcher/data_sha256.h"
#include <curl/curl.h>
#include <switch.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unistd.h>
#include <fcntl.h>

namespace pal4::switch_update {
namespace {
namespace fs = std::filesystem;
bool Segment(std::string_view s) {
    return !s.empty() && s.size() <= 100 && s.find("..") == s.npos &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                      c == '-' || c == '.';
           });
}
bool Repo(std::string_view s) {
    const auto pos = s.find('/');
    return pos != s.npos && s.find('/', pos + 1) == s.npos && Segment(s.substr(0, pos)) &&
           Segment(s.substr(pos + 1));
}
bool Target(std::string_view s) {
    return s.starts_with("sdmc:/switch/") && s.ends_with(".nro") && s.find("..") == s.npos &&
           s.find('\\') == s.npos && s.find(':', 5) == s.npos;
}
// The player host owns socketInitializeDefault/socketExit for the process.
// Never tear down libcurl global state while another platform component uses it.
struct Network {
    Network() {
        static std::once_flag once;
        static CURLcode result = CURLE_FAILED_INIT;
        std::call_once(once, [] { result = curl_global_init(CURL_GLOBAL_DEFAULT); });
        if (result != CURLE_OK)
            throw std::runtime_error("HTTPS 初始化失败");
    }
};
struct CurlUrl {
    CURLU *u = curl_url();
    ~CurlUrl() {
        if (u)
            curl_url_cleanup(u);
    }
};
bool Trusted(std::string_view url, std::string_view repo, std::string_view tag, std::string_view file,
             bool index) {
    CurlUrl u;
    if (!u.u || curl_url_set(u.u, CURLUPART_URL, std::string(url).c_str(), 0) != CURLUE_OK)
        return false;
    auto get = [&](CURLUPart p) {
        char *v = nullptr;
        std::string s;
        if (curl_url_get(u.u, p, &v, 0) == CURLUE_OK) {
            s = v;
            curl_free(v);
        }
        return s;
    };
    const auto scheme = get(CURLUPART_SCHEME), host = get(CURLUPART_HOST), path = get(CURLUPART_PATH),
               port = get(CURLUPART_PORT);
    if (scheme != "https" || !get(CURLUPART_USER).empty() || !get(CURLUPART_PASSWORD).empty() ||
        !get(CURLUPART_FRAGMENT).empty() || (!port.empty() && port != "443"))
        return false;
    if (index) {
        const auto suffix = "/" + std::string(repo) + "/raw/switch-update/latest.json";
        return (host == "gitee.com" || host == "raw.giteeusercontent.com") && path == suffix;
    }
    const auto canonical =
        "/" + std::string(repo) + "/releases/download/" + std::string(tag) + "/" + std::string(file);
    if (host == "gitee.com") {
        if (!get(CURLUPART_QUERY).empty())
            return false;
        if (path == canonical)
            return true;
        const auto prefix = "/" + std::string(repo) + "/attach_files/";
        const auto suffix = "/download/" + std::string(file);
        if (!path.starts_with(prefix) || !path.ends_with(suffix) ||
            path.size() <= prefix.size() + suffix.size())
            return false;
        return std::all_of(path.begin() + prefix.size(), path.end() - suffix.size(),
                           [](unsigned char c) { return c >= '0' && c <= '9'; });
    }
    if (host != "foruda.gitee.com")
        return false;
    const auto prefix = std::string("/attach_file/");
    if (!path.starts_with(prefix))
        return false;
    const auto slash = path.find('/', prefix.size());
    if (slash == path.npos || slash == prefix.size())
        return false;
    if (!std::all_of(path.begin() + prefix.size(), path.begin() + slash,
                     [](unsigned char c) { return c >= '0' && c <= '9'; }))
        return false;
    auto actual = path.substr(slash + 1), expected = std::string(file);
    std::transform(actual.begin(), actual.end(), actual.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    std::transform(expected.begin(), expected.end(), expected.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return actual == expected;
}
struct Transfer {
    std::string text;
    FILE *file{};
    std::uint64_t count{}, limit{};
    launcher::DataSha256 hash;
    std::function<void(std::uint64_t)> progress;
    std::atomic<bool> *cancelled{};
};
int Progress(void *opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto &t = *static_cast<Transfer *>(opaque);
    return t.cancelled && t.cancelled->load() ? 1 : 0;
}
size_t Write(char *ptr, size_t size, size_t count, void *opaque) {
    auto &t = *static_cast<Transfer *>(opaque);
    if (size && count > (t.limit - t.count) / size)
        return 0;
    const auto n = size * count;
    if (t.file) {
        if (std::fwrite(ptr, 1, n, t.file) != n)
            return 0;
        t.hash.Update(ptr, n);
    } else
        t.text.append(ptr, n);
    t.count += n;
    if (t.progress)
        t.progress(t.count);
    return n;
}
void Fetch(std::string url, const std::string &repo, const std::string &tag, const std::string &file,
           bool index, Transfer &transfer) {
    Network network;
    for (unsigned redirects = 0; redirects <= 3; ++redirects) {
        if (transfer.cancelled && transfer.cancelled->load())
            throw std::runtime_error("已取消请求");
        if (!Trusted(url, repo, tag, file, index))
            throw std::runtime_error("更新地址不受信任");
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> c(curl_easy_init(), curl_easy_cleanup);
        if (!c)
            throw std::runtime_error("HTTPS 初始化失败");
        curl_easy_setopt(c.get(), CURLOPT_URL, url.c_str());
        curl_easy_setopt(c.get(), CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS));
        curl_easy_setopt(c.get(), CURLOPT_FOLLOWLOCATION, 0L);
        curl_easy_setopt(c.get(), CURLOPT_PROXY, "");
        if (!switch_https::Configure(c.get(), switch_https::Service::updates))
            throw std::runtime_error("无法配置更新服务证书");
        curl_easy_setopt(c.get(), CURLOPT_CONNECTTIMEOUT, 5L);
        curl_easy_setopt(c.get(), CURLOPT_TIMEOUT, index ? 15L : 300L);
        curl_easy_setopt(c.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(c.get(), CURLOPT_LOW_SPEED_TIME, 5L);
        curl_easy_setopt(c.get(), CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c.get(), CURLOPT_XFERINFOFUNCTION, &Progress);
        curl_easy_setopt(c.get(), CURLOPT_XFERINFODATA, &transfer);
        curl_easy_setopt(c.get(), CURLOPT_WRITEFUNCTION, &Write);
        curl_easy_setopt(c.get(), CURLOPT_WRITEDATA, &transfer);
        const auto rc = curl_easy_perform(c.get());
        if (rc == CURLE_PEER_FAILED_VERIFICATION)
            throw std::runtime_error("更新服务证书验证失败，请检查主机日期和时间");
        if (rc == CURLE_SSL_CACERT_BADFILE)
            throw std::runtime_error("无法读取更新根证书，请重新安装主程序");
        long status{};
        curl_easy_getinfo(c.get(), CURLINFO_RESPONSE_CODE, &status);
        if (rc != CURLE_OK)
            throw std::runtime_error(std::string("HTTPS 请求失败: ") + curl_easy_strerror(rc));
        if (status == 200)
            return;
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            char *next = nullptr;
            curl_easy_getinfo(c.get(), CURLINFO_REDIRECT_URL, &next);
            if (!next || redirects == 3)
                throw std::runtime_error("更新重定向无效");
            url = next;
            if (transfer.file) {
                if (std::fflush(transfer.file) || ftruncate(fileno(transfer.file), 0) ||
                    std::fseek(transfer.file, 0, SEEK_SET))
                    throw std::runtime_error("更新暂存重置失败");
                transfer.hash = launcher::DataSha256{};
            } else
                transfer.text.clear();
            transfer.count = 0;
            continue;
        }
        if (index && status == 404)
            throw std::runtime_error("Switch 更新频道尚未发布");
        throw std::runtime_error("更新服务器 HTTP " + std::to_string(status));
    }
    throw std::runtime_error("更新重定向过多");
}
} // namespace
struct Client::Impl {
    std::string repo, current, target, temporary;
    mutable std::mutex mutex;
    Snapshot state;
    launcher::UpdateManifest manifest;
    std::atomic<bool> cancelled{};
    std::thread worker;
    Impl(std::string r, std::string c, std::string t)
        : repo(std::move(r)), current(std::move(c)), target(std::move(t)), temporary(target + ".download") {}
    void failure(const std::exception &e) {
        std::lock_guard lock(mutex);
        state.phase = Phase::error;
        state.error = e.what();
    }
    bool launch(Phase phase, std::function<void()> fn) {
        {
            std::lock_guard lock(mutex);
            if (state.phase == Phase::checking || state.phase == Phase::downloading ||
                state.phase == Phase::installing)
                return false;
        }
        // The UI is the sole caller. A published result may precede thread
        // teardown; reap it before reusing the shared state for the next task.
        if (worker.joinable()) worker.join();
        {
            std::lock_guard lock(mutex);
            state.phase = phase;
            state.error.clear();
            cancelled = false;
        }
        try {
            worker = std::thread([this, fn = std::move(fn)] {
                try {
                    fn();
                } catch (const std::exception &e) {
                    failure(e);
                }
            });
        } catch (const std::exception &e) {
            failure(e);
            return false;
        }
        return true;
    }
};
Client::Client(std::string r, std::string v, std::string t)
    : impl_(std::make_unique<Impl>(std::move(r), std::move(v), std::move(t))) {
}
Client::~Client() {
    cancel();
    // hbloader unmaps the NRO on return. A detached task cannot safely
    // outlive that handoff, even if all its data is reference counted.
    if (impl_->worker.joinable()) impl_->worker.join();
}
void Client::cancel() noexcept {
    impl_->cancelled = true;
    std::lock_guard lock(impl_->mutex);
    if (impl_->state.phase == Phase::ready_to_install) {
        std::error_code ignored;
        fs::remove(impl_->temporary, ignored);
        impl_->state.phase = Phase::available;
        impl_->state.received = 0;
    }
}
Snapshot Client::snapshot() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->state;
}
bool Client::startCheck() {
    auto &p = *impl_;
    return p.launch(Phase::checking, [&p] {
        if (!Repo(p.repo))
            throw std::runtime_error("未配置 Gitee 更新仓库");
        Transfer t;
        t.limit = 4096;
        t.cancelled = &p.cancelled;
        Fetch("https://gitee.com/" + p.repo + "/raw/switch-update/latest.json", p.repo, "", "", true, t);
        if (p.cancelled)
            throw std::runtime_error("已取消检查");
        auto m = launcher::ParseManifest(t.text, launcher::Platform::switch_nro);
        const bool newer = launcher::NewerVersion(m.version, p.current);
        std::lock_guard lock(p.mutex);
        p.manifest = std::move(m);
        p.state.versionName = p.manifest.version;
        p.state.releaseNotes = p.manifest.releaseNotes;
        p.state.total = p.manifest.size;
        p.state.received = 0;
        p.state.updateAvailable = newer;
        p.state.phase = newer ? Phase::available : Phase::up_to_date;
    });
}
bool Client::startDownload() {
    auto &p = *impl_;
    {
        std::lock_guard lock(p.mutex);
        if (p.state.phase != Phase::available)
            return false;
    }
    return p.launch(Phase::downloading, [&p] {
        if (!Target(p.target))
            throw std::runtime_error("当前不是可更新的 SD 卡 NRO，请手动更新");
        const auto m = p.manifest;
        int fd = -1;
        for (unsigned i = 0; i < 1000 && fd < 0; ++i) {
            p.temporary = p.target + ".download." + std::to_string(i);
            fd = open(p.temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
            if (fd < 0 && errno != EEXIST)
                throw std::runtime_error("无法创建更新暂存文件");
        }
        if (fd < 0)
            throw std::runtime_error("没有可用的更新暂存文件名");
        FILE *f = fdopen(fd, "wb");
        if (!f) {
            close(fd);
            std::error_code ec;
            fs::remove(p.temporary, ec);
            throw std::runtime_error("无法打开更新暂存文件");
        }
        try {
            Transfer t;
            t.file = f;
            t.limit = m.size;
            t.cancelled = &p.cancelled;
            t.progress = [&p](auto n) {
                std::lock_guard lock(p.mutex);
                p.state.received = n;
            };
            Fetch("https://gitee.com/" + p.repo + "/releases/download/" + m.tag + "/" + m.file, p.repo, m.tag,
                  m.file, false, t);
            if (std::fflush(f) || fsync(fileno(f)))
                throw std::runtime_error("写入更新失败");
            if (std::fclose(f)) {
                f = nullptr;
                throw std::runtime_error("关闭更新文件失败");
            }
            f = nullptr;
            if (!launcher::VerifiedPayload(m, t.count, t.hash.Finish()))
                throw std::runtime_error("更新文件大小或 SHA-256 不匹配");
            std::ifstream in(p.temporary, std::ios::binary);
            char magic[4]{};
            in.seekg(16);
            in.read(magic, 4);
            if (!in || std::string_view(magic, 4) != "NRO0")
                throw std::runtime_error("更新文件不是 NRO");
            std::lock_guard lock(p.mutex);
            if (p.cancelled)
                throw std::runtime_error("已取消下载");
            p.state.phase = Phase::ready_to_install;
        } catch (...) {
            if (f)
                std::fclose(f);
            std::error_code ec;
            fs::remove(p.temporary, ec);
            throw;
        }
    });
}
std::string Client::installAndRestart() {
    auto &p = *impl_;
    {
        std::lock_guard lock(p.mutex);
        if (p.state.phase != Phase::ready_to_install)
            return "没有已验证的更新";
        p.state.phase = Phase::installing;
    }
    try {
        if (!fs::exists(p.target))
            throw std::runtime_error("原 NRO 不存在，未替换");
        std::string backup;
        for (unsigned i = 0; i < 1000; ++i) {
            auto candidate = p.target + ".previous." + std::to_string(i);
            if (!fs::exists(candidate)) {
                backup = std::move(candidate);
                break;
            }
        }
        if (backup.empty())
            throw std::runtime_error("没有可用的更新备份文件名");
        std::ifstream input(p.temporary, std::ios::binary);
        if (!input)
            throw std::runtime_error("更新暂存文件不存在");
        launcher::DataSha256 hash;
        std::array<char, 65536> buffer{};
        std::uint64_t count{};
        while (input) {
            input.read(buffer.data(), buffer.size());
            const auto n = input.gcount();
            if (n > 0) {
                count += static_cast<std::uint64_t>(n);
                if (count > p.manifest.size)
                    throw std::runtime_error("更新暂存文件大小不匹配");
                hash.Update(buffer.data(), static_cast<std::size_t>(n));
            }
        }
        if (!input.eof() || !launcher::VerifiedPayload(p.manifest, count, hash.Finish()))
            throw std::runtime_error("更新暂存文件校验失败");
        input.close();
        fs::rename(p.target, backup);
        try {
            fs::rename(p.temporary, p.target);
        } catch (...) {
            fs::rename(backup, p.target);
            throw;
        }
        bool scheduled = envHasNextLoad() && R_SUCCEEDED(envSetNextLoad(p.target.c_str(), p.target.c_str()));
        {
            std::lock_guard lock(p.mutex);
            p.state.phase = Phase::installed;
        }
        return scheduled ? "" : "已安装，请从 hbmenu 手动重启";
    } catch (const std::exception &e) {
        p.failure(e);
        return e.what();
    }
}
} // namespace pal4::switch_update
