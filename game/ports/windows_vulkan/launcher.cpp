#include "launcher.h"
#include "core/launcher/launcher_flow.h"
#include "core/launcher/update_manifest.h"
#include "core/launcher/data_sha256.h"
#include "core/launcher/data_import.h"
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <winhttp.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <cwctype>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef PAL4_WINDOWS_UPDATE_REPOSITORY
#define PAL4_WINDOWS_UPDATE_REPOSITORY ""
#endif
#ifndef PAL4_LAUNCHER_VERSION
#define PAL4_LAUNCHER_VERSION ""
#endif
namespace pal4::sdl_game {
namespace {
constexpr int kPath = 100, kBrowse = 101, kStart = 102, kUpdate = 103, kSettings = 104, kImport = 105,
              kOverwrite = 106;
std::wstring Wide(std::string_view s) {
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    if (!n)
        throw std::runtime_error("invalid UTF-8");
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), out.data(), n);
    return out;
}
std::wstring Text(HWND control) {
    int n = GetWindowTextLengthW(control);
    std::wstring v(n + 1, L'\0');
    GetWindowTextW(control, v.data(), n + 1);
    v.resize(n);
    return v;
}
bool ValidRepository(std::string_view s) {
    return !s.empty() && s.find('/') != s.npos && s.find("..") == s.npos &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' ||
                      c == '-' || c == '_' || c == '.';
           });
}
std::wstring RegexQuote(std::wstring_view value) {
    std::wstring out;
    for (wchar_t c : value) {
        if (std::wstring_view(L"\\.^$|()[]{}*+?").find(c) != std::wstring_view::npos)
            out += L'\\';
        out += c;
    }
    return out;
}
struct Internet {
    HINTERNET h{};
    explicit Internet(HINTERNET v) : h(v) {
        if (!h)
            throw std::runtime_error("network request failed");
    }
    ~Internet() {
        if (h)
            WinHttpCloseHandle(h);
    }
};
std::vector<unsigned char> Fetch(std::wstring_view path, std::uint64_t limit,
                                 const std::function<void(const unsigned char *, std::size_t)> &sink = {}) {
    Internet session(WinHttpOpen(L"OpenPAL4 launcher", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0));
    WinHttpSetTimeouts(session.h, 5000, 5000, 10000, 10000);
    std::wstring p(path), host = L"gitee.com";
    const auto repo = Wide(PAL4_WINDOWS_UPDATE_REPOSITORY);
    const bool index = p.find(L"/raw/windows-update/latest.json") != p.npos;
    const auto filename = p.substr(p.find_last_of(L'/') + 1);
    for (unsigned redirects = 0; redirects <= 3; ++redirects) {
        Internet connection(WinHttpConnect(session.h, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
        Internet request(WinHttpOpenRequest(connection.h, L"GET", p.c_str(), nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        DWORD disabled = WINHTTP_DISABLE_REDIRECTS;
        if (!WinHttpSetOption(request.h, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
            throw std::runtime_error("cannot disable automatic redirects");
        if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                                0) ||
            !WinHttpReceiveResponse(request.h, nullptr))
            throw std::runtime_error("HTTPS request failed");
        DWORD status = 0, size = sizeof(status);
        if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                 &status, &size, nullptr))
            throw std::runtime_error("update server status missing");
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (redirects == 3)
                throw std::runtime_error("too many update redirects");
            DWORD bytes = 0;
            WinHttpQueryHeaders(request.h, WINHTTP_QUERY_LOCATION, nullptr, nullptr, &bytes, nullptr);
            if (!bytes || bytes > 16384)
                throw std::runtime_error("invalid update redirect");
            std::wstring url(bytes / sizeof(wchar_t), L'\0');
            if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_LOCATION, nullptr, url.data(), &bytes, nullptr))
                throw std::runtime_error("missing update redirect");
            while (!url.empty() && url.back() == L'\0')
                url.pop_back();
            URL_COMPONENTSW u{};
            u.dwStructSize = sizeof(u);
            u.dwHostNameLength = u.dwUrlPathLength = u.dwExtraInfoLength = u.dwUserNameLength =
                u.dwPasswordLength = DWORD(-1);
            if (!WinHttpCrackUrl(url.c_str(), DWORD(url.size()), 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS ||
                u.nPort != 443 || u.dwUserNameLength || u.dwPasswordLength)
                throw std::runtime_error("untrusted update redirect");
            std::wstring nextHost(u.lpszHostName, u.dwHostNameLength),
                nextPath(u.lpszUrlPath, u.dwUrlPathLength),
                extra(u.lpszExtraInfo ? u.lpszExtraInfo : L"", u.dwExtraInfoLength);
            std::transform(nextHost.begin(), nextHost.end(), nextHost.begin(),
                           [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
            if (extra.find(L'#') != extra.npos)
                throw std::runtime_error("untrusted update redirect fragment");
            bool trusted = false;
            if (index)
                trusted = nextHost == L"raw.giteeusercontent.com" &&
                          nextPath == L"/" + repo + L"/raw/windows-update/latest.json";
            else if (nextHost == L"gitee.com")
                trusted =
                    extra.empty() && std::regex_match(nextPath, std::wregex(L"/" + RegexQuote(repo) +
                                                                            L"/attach_files/[0-9]+/download/" +
                                                                            RegexQuote(filename)));
            else if (nextHost == L"foruda.gitee.com")
                trusted = std::regex_match(nextPath, std::wregex(L"/attach_file/[0-9]+/" + RegexQuote(filename),
                                                                 std::regex_constants::icase));
            if (!trusted)
                throw std::runtime_error("untrusted update redirect target");
            host = std::move(nextHost);
            p = nextPath + extra;
            continue;
        }
        if (index && status == 404)
            throw std::runtime_error("Windows 更新频道尚未发布");
        if (status != 200)
            throw std::runtime_error("更新服务器 HTTP " + std::to_string(status));
        std::vector<unsigned char> result;
        std::array<unsigned char, 65536> block{};
        DWORD got = 0;
        std::uint64_t total = 0;
        do {
            if (!WinHttpReadData(request.h, block.data(), DWORD(block.size()), &got))
                throw std::runtime_error("update download failed");
            total += got;
            if (total > limit)
                throw std::runtime_error("update exceeds declared size");
            if (sink)
                sink(block.data(), got);
            else
                result.insert(result.end(), block.begin(), block.begin() + got);
        } while (got);
        return result;
    }
    throw std::runtime_error("update redirect failed");
}
struct Result {
    pal4::launcher::UpdateManifest manifest;
    std::wstring message;
    std::filesystem::path staged;
    bool available{};
};
Result CheckUpdate() {
    const std::string repo = PAL4_WINDOWS_UPDATE_REPOSITORY, version = PAL4_LAUNCHER_VERSION;
    if (!ValidRepository(repo) || version.empty())
        throw std::runtime_error("Windows update repository/version not configured");
    auto data = Fetch(L"/" + Wide(repo) + L"/raw/windows-update/latest.json", 4096);
    Result r;
    r.manifest = pal4::launcher::ParseManifest(
        std::string_view(reinterpret_cast<const char *>(data.data()), data.size()),
        pal4::launcher::Platform::windows);
    r.available = pal4::launcher::NewerVersion(r.manifest.version, version);
    return r;
}
struct Worker {
    std::atomic<bool> finished{}, cancelled{};
    std::atomic<std::uint64_t> done{};
    Result result;
    pal4::launcher::DataImportResult imported;
    std::string error;
};
Result Download(const pal4::launcher::UpdateManifest &m, Worker &worker) {
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp))
        throw std::runtime_error("temporary directory unavailable");
    const auto dir = std::filesystem::path(temp) / L"OpenPAL4-updates";
    std::filesystem::create_directories(dir);
    const auto target = dir / Wide(m.file);
    auto partial = target;
    partial +=
        L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetCurrentThreadId()) + L".part";
    try {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::runtime_error("cannot stage update");
        std::uint64_t count = 0;
        Fetch(L"/" + Wide(PAL4_WINDOWS_UPDATE_REPOSITORY) + L"/releases/download/" + Wide(m.tag) + L"/" +
                  Wide(m.file),
              m.size, [&](const unsigned char *bytes, std::size_t size) {
                  if (worker.cancelled)
                      throw std::runtime_error("download cancelled");
                  out.write(reinterpret_cast<const char *>(bytes), std::streamsize(size));
                  if (!out)
                      throw std::runtime_error("cannot write update");
                  count += size;
                  worker.done = count;
              });
        out.flush();
        if (!out)
            throw std::runtime_error("cannot flush update");
        out.close();
        std::ifstream staged(partial, std::ios::binary);
        if (!staged)
            throw std::runtime_error("cannot read staged update");
        pal4::launcher::DataSha256 digest;
        std::array<char, 65536> block{};
        std::uint64_t verified = 0;
        while (staged) {
            if (worker.cancelled)
                throw std::runtime_error("download cancelled");
            staged.read(block.data(), block.size());
            const auto size = staged.gcount();
            if (size > 0) {
                digest.Update(block.data(), static_cast<std::size_t>(size));
                verified += size;
            }
        }
        if (!staged.eof() || !pal4::launcher::VerifiedPayload(m, verified, digest.Finish()))
            throw std::runtime_error("update SHA-256 or size mismatch");
        staged.close();
        if (worker.cancelled)
            throw std::runtime_error("download cancelled");
        if (!MoveFileExW(partial.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("cannot finalize update");
        Result result;
        result.staged = target;
        return result;
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(partial, ignored);
        throw;
    }
}
struct Window {
    HWND window{}, path{}, update{}, status{}, savePath{}, overwrite{};
    HFONT font{};
    pal4::launcher::Flow flow;
    pal4::launcher::UpdateManifest manifest;
    std::shared_ptr<Worker> work;
    bool download{}, importing{}, started{}, silent{};
    std::optional<std::filesystem::path> selected;
};
std::filesystem::path SaveDirectory(HWND pathControl) {
    std::error_code error;
    const auto path = std::filesystem::absolute(std::filesystem::path(Text(pathControl)), error);
    if (error || path.empty() || path.parent_path().empty())
        throw std::runtime_error("无效的资源目录路径");
    return path.parent_path() / L"save";
}
void RefreshSavePath(Window &window) {
    try {
        const auto text = SaveDirectory(window.path).wstring();
        SetWindowTextW(window.savePath, text.c_str());
    } catch (...) {
        SetWindowTextW(window.savePath, L"请选择有效资源目录");
    }
}
void StartImport(Window &window, std::filesystem::path package, std::filesystem::path save, bool overwrite) {
    window.work = std::make_shared<Worker>();
    window.importing = true;
    window.download = false;
    window.silent = false;
    auto worker = window.work;
    std::thread([worker, package = std::move(package), save = std::move(save), overwrite] {
        try {
            std::ifstream input(package, std::ios::binary);
            if (!input)
                throw std::runtime_error("无法打开存档包");
            pal4::launcher::DataLocations locations;
            locations.root = save.parent_path();
            locations.saveDirectory = save;
            worker->imported = pal4::launcher::ImportSavePackage(locations, input, overwrite);
        } catch (const std::exception &e) {
            worker->error = e.what();
        }
        worker->finished.store(true, std::memory_order_release);
    }).detach();
    SetTimer(window.window, 1, 100, nullptr);
}
void StartWorker(Window &window, bool download, bool silent) {
    window.work = std::make_shared<Worker>();
    window.download = download;
    window.silent = silent;
    auto worker = window.work;
    auto manifest = window.manifest;
    std::thread([worker, manifest, download] {
        try {
            worker->result = download ? Download(manifest, *worker) : CheckUpdate();
        } catch (const std::exception &e) {
            worker->error = e.what();
        }
        worker->finished.store(true, std::memory_order_release);
    }).detach();
    SetTimer(window.window, 1, 100, nullptr);
}
std::wstring SavedPath() {
    HKEY key{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\OpenPAL4\\Launcher", 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS)
        return {};
    DWORD type = 0, bytes = 0;
    std::wstring result;
    if (RegQueryValueExW(key, L"GameData", nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS &&
        type == REG_SZ && bytes >= sizeof(wchar_t) && bytes <= 32768) {
        result.resize(bytes / sizeof(wchar_t));
        if (RegQueryValueExW(key, L"GameData", nullptr, &type, reinterpret_cast<BYTE *>(result.data()),
                             &bytes) != ERROR_SUCCESS)
            result.clear();
        while (!result.empty() && result.back() == L'\0')
            result.pop_back();
    }
    RegCloseKey(key);
    return result;
}
void SavePath(const std::wstring &path) {
    HKEY key{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\OpenPAL4\\Launcher", 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &key, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(key, L"GameData", 0, REG_SZ, reinterpret_cast<const BYTE *>(path.c_str()),
                       DWORD((path.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
    }
}
HWND Control(HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style, int id, int x, int y, int width,
             int height) {
    auto control = CreateWindowExW(cls == std::wstring_view(L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, text,
                                   WS_CHILD | WS_VISIBLE | style, x, y, width, height, parent,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    return control;
}
void ApplyFont(HWND window, HFONT font) {
    for (auto child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}
LRESULT CALLBACK Procedure(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    auto *p = reinterpret_cast<Window *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        p = static_cast<Window *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        p->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(p));
    }
    if (!p)
        return DefWindowProcW(window, msg, wp, lp);
    if (msg == WM_CREATE) {
        const auto dc = GetDC(window);
        const int dpi = GetDeviceCaps(dc, LOGPIXELSY);
        ReleaseDC(window, dc);
        const auto scale = [dpi](int n) { return MulDiv(n, dpi, 96); };
        p->font = CreateFontW(-scale(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        Control(window, L"STATIC", L"原版游戏资源目录（gamedata）", 0, 0, scale(16), scale(16), scale(420),
                scale(24));
        p->path =
            Control(window, L"EDIT", L"", ES_AUTOHSCROLL, kPath, scale(16), scale(44), scale(410), scale(29));
        Control(window, L"BUTTON", L"浏览…", BS_PUSHBUTTON, kBrowse, scale(435), scale(42), scale(88),
                scale(32));
        Control(window, L"BUTTON", L"开始游戏", BS_PUSHBUTTON, kStart, scale(16), scale(92), scale(115),
                scale(36));
        Control(window, L"BUTTON", L"游戏设置", BS_PUSHBUTTON, kSettings, scale(141), scale(92), scale(115),
                scale(36));
        p->update = Control(window, L"BUTTON", L"检查更新", BS_PUSHBUTTON, kUpdate, scale(266), scale(92),
                            scale(130), scale(36));
        Control(window, L"BUTTON", L"退出", BS_PUSHBUTTON, IDCANCEL, scale(406), scale(92), scale(117),
                scale(36));
        p->status = Control(window, L"STATIC", L"", 0, 0, scale(16), scale(140), scale(505), scale(28));
        Control(window, L"BUTTON", L"导入存档…", BS_PUSHBUTTON, kImport, scale(16), scale(180), scale(130),
                scale(36));
        p->overwrite = Control(window, L"BUTTON", L"覆盖已有存档（先备份）", BS_AUTOCHECKBOX, kOverwrite,
                               scale(160), scale(184), scale(275), scale(28));
        Control(window, L"STATIC", L"目标存档目录：", 0, 0, scale(16), scale(226), scale(140), scale(25));
        p->savePath = Control(window, L"EDIT", L"", ES_READONLY | ES_AUTOHSCROLL, 0, scale(16), scale(254),
                              scale(507), scale(28));
        ApplyFont(window, p->font);
        if (p->flow.BeginCheck())
            StartWorker(*p, false, true);
        return 0;
    }
    if (msg == WM_COMMAND) {
        if (LOWORD(wp) == kPath && HIWORD(wp) == EN_CHANGE && p->savePath) {
            RefreshSavePath(*p);
            return 0;
        }
        switch (LOWORD(wp)) {
        case kBrowse: {
            BROWSEINFOW info{};
            info.hwndOwner = window;
            info.lpszTitle = L"选择原版 gamedata 目录";
            info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            auto *item = SHBrowseForFolderW(&info);
            if (item) {
                wchar_t path[MAX_PATH]{};
                if (SHGetPathFromIDListW(item, path))
                    SetWindowTextW(p->path, path);
                CoTaskMemFree(item);
            }
            return 0;
        }
        case kSettings:
        case kStart: {
            if (p->importing)
                return 0;
            auto path = std::filesystem::path(Text(p->path));
            std::error_code error;
            path = std::filesystem::absolute(path, error);
            if (error || !std::filesystem::is_regular_file(path / L"PALActor.cpk", error) ||
                !std::filesystem::is_regular_file(path / L"script.cpk", error)) {
                MessageBoxW(window, L"请选择包含 PALActor.cpk 和 script.cpk 的原版 gamedata 目录。",
                            L"资源目录", MB_OK | MB_ICONWARNING);
                return 0;
            }
            SavePath(path.wstring());
            p->selected = std::move(path);
            p->started = LOWORD(wp) == kSettings;
            if (p->work)
                p->work->cancelled = true;
            DestroyWindow(window);
            return 0;
        }
        case kImport: {
            if (p->importing || (p->work && !p->silent))
                return 0;
            wchar_t file[32768]{};
            OPENFILENAMEW dialog{};
            dialog.lStructSize = sizeof(dialog);
            dialog.hwndOwner = window;
            dialog.lpstrFilter = L"仙剑四存档包 (*.pal4save)\0*.pal4save\0\0";
            dialog.lpstrFile = file;
            dialog.nMaxFile = static_cast<DWORD>(std::size(file));
            dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if (!GetOpenFileNameW(&dialog)) {
                if (CommDlgExtendedError())
                    MessageBoxW(window, L"无法打开文件选择窗口。", L"导入存档", MB_OK | MB_ICONERROR);
                return 0;
            }
            try {
                const auto save = SaveDirectory(p->path);
                if (p->work) {
                    p->work->cancelled = true;
                    p->work.reset();
                }
                if (!p->flow.BeginImport(true))
                    throw std::runtime_error("启动器正在处理其他操作");
                StartImport(*p, file, save, SendMessageW(p->overwrite, BM_GETCHECK, 0, 0) == BST_CHECKED);
                EnableWindow(GetDlgItem(window, kStart), FALSE);
                EnableWindow(GetDlgItem(window, kSettings), FALSE);
                EnableWindow(GetDlgItem(window, kImport), FALSE);
                EnableWindow(GetDlgItem(window, kBrowse), FALSE);
                EnableWindow(p->path, FALSE);
                EnableWindow(p->overwrite, FALSE);
                EnableWindow(p->update, FALSE);
                SetWindowTextW(p->status, L"正在导入存档，请稍候…");
            } catch (const std::exception &e) {
                p->work.reset();
                p->importing = false;
                p->flow.FinishImport(e.what());
                MessageBoxW(window, (L"导入失败：" + Wide(e.what())).c_str(), L"导入存档",
                            MB_OK | MB_ICONERROR);
            }
            return 0;
        }
        case kUpdate:
            if (p->work)
                return 0;
            if (p->flow.State().available && p->flow.ShowUpdateDetails()) {
                const auto details = L"发现 Windows 版本 " + Wide(p->manifest.version) + L"\n\n" +
                                     Wide(p->manifest.releaseNotes) + L"\n\n是否下载？";
                if (MessageBoxW(window, details.c_str(), L"更新说明", MB_YESNO | MB_ICONQUESTION) == IDYES &&
                    p->flow.BeginDownload()) {
                    StartWorker(*p, true, false);
                    SetWindowTextW(p->status, L"下载中 0%");
                } else
                    p->flow.DismissDetails();
            } else if (p->flow.BeginCheck()) {
                SetWindowTextW(p->status, L"正在检查更新…");
                StartWorker(*p, false, false);
            }
            return 0;
        case IDCANCEL:
            if (p->importing)
                return 0;
            if (p->work)
                p->work->cancelled = true;
            DestroyWindow(window);
            return 0;
        }
    }
    if (msg == WM_TIMER && p->work) {
        auto work = p->work;
        if (p->download && p->manifest.size) {
            p->flow.ReportProgress(work->done.load(), p->manifest.size);
            const auto &progress = p->flow.State();
            const auto percent = progress.done * 100 / progress.total;
            const auto text = L"下载中 " + std::to_wstring(percent) + L"%";
            SetWindowTextW(p->status, text.c_str());
        }
        if (!work->finished.load(std::memory_order_acquire))
            return 0;
        KillTimer(window, 1);
        if (p->importing) {
            p->work.reset();
            p->importing = false;
            p->flow.FinishImport(work->error);
            for (const int id : {kStart, kSettings, kImport, kBrowse, kPath, kOverwrite, kUpdate})
                EnableWindow(GetDlgItem(window, id), TRUE);
            if (!work->error.empty()) {
                SetWindowTextW(p->status, L"存档导入失败，可重试。");
                MessageBoxW(window, (L"导入失败：" + Wide(work->error)).c_str(), L"导入存档",
                            MB_OK | MB_ICONERROR);
            } else {
                const auto summary = L"已导入 " + std::to_wstring(work->imported.savedSlots) +
                                     L" 个存档，跳过 " + std::to_wstring(work->imported.skippedSlots) +
                                     L" 个。";
                SetWindowTextW(p->status, summary.c_str());
                MessageBoxW(window, summary.c_str(), L"导入存档", MB_OK | MB_ICONINFORMATION);
            }
            return 0;
        }
        const bool download = p->download, silent = p->silent;
        p->work.reset();
        if (!work->error.empty()) {
            if (download)
                p->flow.FinishDownload(work->error);
            else
                p->flow.FinishCheck({}, false, work->error);
            SetWindowTextW(p->status, silent ? L"" : L"更新检查或下载失败，可重试。");
            SetWindowTextW(p->update, silent ? L"检查更新" : L"重试更新");
            if (!silent)
                MessageBoxW(window, (L"更新失败：" + Wide(work->error)).c_str(), L"更新",
                            MB_OK | MB_ICONWARNING);
            return 0;
        }
        if (download) {
            p->flow.FinishDownload();
            p->flow.CancelInstall();
            SetWindowTextW(p->status, L"更新已下载并校验。");
            MessageBoxW(
                window,
                (L"更新已暂存：\n" + work->result.staged.wstring() + L"\n请退出游戏后手动安装。").c_str(),
                L"下载完成", MB_OK | MB_ICONINFORMATION);
        } else {
            p->manifest = work->result.manifest;
            p->flow.FinishCheck({p->manifest.version, p->manifest.releaseNotes, p->manifest.size},
                                work->result.available);
            SetWindowTextW(p->update, work->result.available ? L"发现更新 · 查看" : L"检查更新");
            SetWindowTextW(p->status, work->result.available ? L"有新版本可用。" : L"");
            if (!silent && !work->result.available)
                MessageBoxW(window, L"当前已是最新版本。", L"检查更新", MB_OK);
        }
        return 0;
    }
    if (msg == WM_CLOSE) {
        if (p->importing)
            return 0;
        if (p->work)
            p->work->cancelled = true;
        DestroyWindow(window);
        return 0;
    }
    if (msg == WM_DESTROY) {
        if (p->font)
            DeleteObject(p->font);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wp, lp);
}
} // namespace
std::optional<LauncherChoice> ShowWindowsLauncher(const std::filesystem::path &initial) {
    struct ComScope {
        HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        ~ComScope() {
            if (SUCCEEDED(result))
                CoUninitialize();
        }
    } com;
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.lpfnWndProc = Procedure;
    cls.hInstance = instance;
    cls.lpszClassName = L"OpenPAL4WindowsLauncher";
    cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("launcher window class failed");
    const auto dc = GetDC(nullptr);
    const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    Window state;
    auto window =
        CreateWindowExW(0, cls.lpszClassName, L"仙剑奇侠传四",
                        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                        MulDiv(555, dpi, 96), MulDiv(355, dpi, 96), nullptr, nullptr, instance, &state);
    if (!window)
        throw std::runtime_error("launcher window failed");
    const auto saved = SavedPath();
    SetWindowTextW(state.path, saved.empty() ? initial.wstring().c_str() : saved.c_str());
    RefreshSavePath(state);
    ShowWindow(window, SW_SHOW);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (!state.selected)
        return {};
    return LauncherChoice{*state.selected, state.started};
}
} // namespace pal4::sdl_game
