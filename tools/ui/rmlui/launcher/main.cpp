#include <windows.h>
#include <mapi.h>
#include <richedit.h>
#include <shellapi.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "release_info.h"

namespace fs = std::filesystem;
namespace {
constexpr int Play = 100, Logs = 101, Mail = 102, Changes = 103, Credits = 104;
constexpr int OutputTop = 76;
constexpr wchar_t Recipient[] = L"pal4fun@163.com";
HWND window{}, play{}, mail{}, output{};
HANDLE game{};
bool coloredOutput{};
fs::path root, mod, session, crashRoot, report;

void Status(const std::wstring& text) {
    SetWindowTextW(output, text.c_str());
}

bool Open(const std::wstring& target) {
    return reinterpret_cast<INT_PTR>(
        ShellExecuteW(window, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

bool CheckFiles() {
    std::wstring status;
    std::vector<int> missingLines;
    int line = 0;
    std::error_code error;
    if (!fs::exists(mod / L"config.cfg", error)) {
        const auto config = fs::is_regular_file(root / L"config.cfg", error)
            ? root / L"config.cfg" : mod / L"defaults/config.cfg";
        if (CopyFileW(config.c_str(), (mod / L"config.cfg").c_str(), TRUE)) {
            status += L"已复制默认 config.cfg。\r\n";
            ++line;
        }
    }
    bool ready = true;
    for (const auto* file : {L"mods/openpal4/OpenPAL4-RmlUi.exe",
                             L"mods/openpal4/pal4_d3dx9_native.dll",
                             L"mods/openpal4/SDL2.dll", L"mods/openpal4/config.cfg",
                             L"binkw32.dll", L"Mss32.dll",
                             L"gamedata/ui.cpk", L"gamedata/database.cpk",
                             L"mods/openpal4/gamedatas/ui/manifest.json"}) {
        const auto found = fs::is_regular_file(root / file, error);
        ready &= found;
        if (!found) missingLines.push_back(line);
        status += (found ? L"正常  " : L"缺少  ") + std::wstring(file) + L"\r\n";
        ++line;
    }
    Status(status);
    if (coloredOutput) {
        CHARFORMATW format{};
        format.cbSize = sizeof(format);
        format.dwMask = CFM_COLOR;
        format.crTextColor = RGB(185, 24, 24);
        for (const auto missing : missingLines) {
            const auto first = SendMessageW(output, EM_LINEINDEX, missing, 0);
            if (first < 0) continue;
            const auto count = SendMessageW(output, EM_LINELENGTH, first, 0);
            SendMessageW(output, EM_SETSEL, first, first + count);
            SendMessageW(output, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format));
        }
        SendMessageW(output, EM_SETSEL, 0, 0);
    }
    return ready;
}

std::wstring Decode(const std::string& bytes, UINT page, DWORD flags) {
    const auto size = static_cast<int>(bytes.size());
    const auto count = MultiByteToWideChar(page, flags, bytes.data(), size, nullptr, 0);
    std::wstring text(count, L'\0');
    if (count) MultiByteToWideChar(page, flags, bytes.data(), size, text.data(), count);
    return text;
}

std::wstring ReadLog(const fs::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size <= 0) return {};
    const auto count = size > 8192 ? std::streamoff(8192) : std::streamoff(size);
    file.seekg(-count, std::ios::end);
    std::string bytes(static_cast<size_t>(count), '\0');
    file.read(bytes.data(), count);
    auto text = Decode(bytes, CP_UTF8, MB_ERR_INVALID_CHARS);
    if (text.empty()) text = Decode(bytes, CP_ACP, 0);
    std::wstring lines;
    for (auto ch : text) {
        if (ch == L'\n' && (lines.empty() || lines.back() != L'\r')) lines += L'\r';
        lines += ch;
    }
    return lines;
}

void Start() {
    if (game || !CheckFiles()) return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t name[100]{};
    swprintf_s(name, L"%04u%02u%02u-%02u%02u%02u",
        time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
    std::error_code error;
    const auto logRoot = mod / L"logs";
    fs::create_directories(logRoot, error);
    bool created = false;
    for (unsigned suffix = 0; !error && !created; ++suffix) {
        const auto label = suffix ? std::wstring(name) + L"-" + std::to_wstring(suffix) : name;
        session = logRoot / label;
        crashRoot = session / L"crash";
        if (crashRoot.native().size() + 48 >= MAX_PATH) break;
        created = fs::create_directory(session, error);
        if (error == std::errc::file_exists) error.clear();
    }
    if (!created) {
        Status(L"无法创建本次运行的日志目录，请检查游戏目录写入权限和路径长度。");
        return;
    }
    report.clear();
    EnableWindow(mail, FALSE);
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    const auto log = [&](const wchar_t* name) {
        return CreateFileW((session / name).c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                           &inherit, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    };
    HANDLE out = log(L"stdout.log"), err = log(L"stderr.log");
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input;
    startup.hStdOutput = out;
    startup.hStdError = err;
    PROCESS_INFORMATION child{};
    const auto exe = mod / L"OpenPAL4-RmlUi.exe";
    auto command = L"\"" + exe.native() + L"\" \"" +
        (root / L"config.cfg").native() + L"\" --play";
    const auto configured = SetEnvironmentVariableW(L"PAL4_MOD_ROOT", mod.c_str()) &&
        SetEnvironmentVariableW(L"PAL4_RMLUI_DATA", (mod / L"gamedatas/ui").c_str()) &&
        SetEnvironmentVariableW(L"PAL4_REPORT_DIRECTORY", crashRoot.c_str()) &&
        SetEnvironmentVariableW(L"PAL4_REPORT_SESSION_DIR", session.c_str());
    const auto started = configured && out != INVALID_HANDLE_VALUE &&
        err != INVALID_HANDLE_VALUE && input != INVALID_HANDLE_VALUE &&
        CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW, nullptr, root.c_str(), &startup, &child);
    const DWORD code = GetLastError();
    SetEnvironmentVariableW(L"PAL4_MOD_ROOT", nullptr);
    SetEnvironmentVariableW(L"PAL4_RMLUI_DATA", nullptr);
    SetEnvironmentVariableW(L"PAL4_REPORT_DIRECTORY", nullptr);
    SetEnvironmentVariableW(L"PAL4_REPORT_SESSION_DIR", nullptr);
    for (auto handle : {out, err, input}) if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    if (!started) {
        report = session;
        EnableWindow(mail, TRUE);
        Status(L"启动失败，Windows 错误码 " + std::to_wstring(code) +
               L"。\r\n日志目录： " + session.native());
        return;
    }
    CloseHandle(child.hThread);
    game = child.hProcess;
    EnableWindow(play, FALSE);
    Status(L"游戏正在运行。\r\n日志目录： " + session.native());
    SetTimer(window, 1, 350, nullptr);
}

void PollGame() {
    if (!game || WaitForSingleObject(game, 0) != WAIT_OBJECT_0) return;
    KillTimer(window, 1);
    DWORD code{};
    GetExitCodeProcess(game, &code);
    CloseHandle(game);
    game = nullptr;
    EnableWindow(play, TRUE);
    std::error_code error;
    if (fs::is_regular_file(crashRoot / L"report.json", error) ||
        fs::is_regular_file(crashRoot / L"crash.dmp", error)) {
        report = crashRoot;
    }
    if (code && report.empty()) report = session;
    EnableWindow(mail, !report.empty());
    auto logs = ReadLog(session / L"stderr.log");
    if (logs.empty()) logs = ReadLog(session / L"stdout.log");
    auto status = (report.empty() ? L"游戏已退出。" : L"游戏异常退出，可通过邮件提交报告。") +
        std::wstring(L"\r\n退出码： ") + std::to_wstring(code) +
        L"\r\n日志目录： " + session.native();
    if (!report.empty() && report != session) status += L"\r\n崩溃报告： " + report.native();
    Status(status + L"\r\n\r\n" + logs);
}

std::string MailPath(const fs::path& path) {
    BOOL substituted{};
    const auto convert = [&](const wchar_t* value) {
        const auto length = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, value,
                                               -1, nullptr, 0, nullptr, nullptr);
        std::string bytes(length, '\0');
        if (length) WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, value, -1,
                                       bytes.data(), length, nullptr, &substituted);
        return substituted ? std::string{} : bytes;
    };
    auto result = convert(path.c_str());
    if (!result.empty()) return result;
    wchar_t shortPath[MAX_PATH]{};
    const auto length = GetShortPathNameW(path.c_str(), shortPath, MAX_PATH);
    return length && length < MAX_PATH ? convert(shortPath) : std::string{};
}

void Compose() {
    if (report.empty()) return;
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    auto module = LoadLibraryW((fs::path(system) / L"mapi32.dll").c_str());
    using Send = ULONG (WINAPI*)(LHANDLE, ULONG_PTR, lpMapiMessage, FLAGS, ULONG);
    const auto send = module ? reinterpret_cast<Send>(GetProcAddress(module, "MAPISendMail")) : nullptr;
    std::vector<std::string> paths;
    std::error_code error;
    bool encodable = true;
    for (const auto& path : {report / L"report.json", report / L"crash.dmp",
                             session / L"stdout.log", session / L"stderr.log"}) {
        if (!fs::is_regular_file(path, error)) continue;
        auto encoded = MailPath(path);
        if (encoded.empty()) encodable = false;
        else paths.push_back(std::move(encoded));
    }
    ULONG result = MAPI_E_FAILURE;
    if (send && encodable) {
        std::vector<MapiFileDesc> files;
        for (auto& path : paths) {
            MapiFileDesc file{};
            file.nPosition = static_cast<ULONG>(-1);
            file.lpszPathName = path.data();
            files.push_back(file);
        }
        char address[] = "SMTP:pal4fun@163.com";
        char subject[] = "OpenPAL4 RmlUI crash report";
        char body[] = "Please describe what happened before the game exited. Review the attached files before sending.";
        MapiRecipDesc to{};
        to.ulRecipClass = MAPI_TO;
        to.lpszAddress = address;
        MapiMessage message{};
        message.lpszSubject = subject;
        message.lpszNoteText = body;
        message.nRecipCount = 1;
        message.lpRecips = &to;
        message.nFileCount = static_cast<ULONG>(files.size());
        message.lpFiles = files.data();
        result = send(0, reinterpret_cast<ULONG_PTR>(window), &message, MAPI_LOGON_UI | MAPI_DIALOG, 0);
    }
    if (module) FreeLibrary(module);
    if (result == SUCCESS_SUCCESS || result == MAPI_E_USER_ABORT) return;
    const auto opened = Open(std::wstring(L"mailto:") + Recipient + L"?subject=OpenPAL4%20RmlUI%20crash%20report");
    bool copied = true;
    if (report != session) {
        for (const auto* name : {L"stdout.log", L"stderr.log"}) {
            const auto source = session / name;
            if (fs::is_regular_file(source, error)) {
                fs::copy_file(source, report / name, fs::copy_options::overwrite_existing, error);
                copied &= !error;
            }
        }
    }
    const auto folderOpened = Open(report.native());
    std::wstring guidance = opened ? L"已打开邮件草稿。请手动添加报告附件。" :
        L"未能打开邮件客户端。请用网页邮箱发给 pal4fun@163.com。";
    guidance += folderOpened ? L"\r\n附件目录已打开：" : L"\r\n请手动打开附件目录：";
    guidance += L"\r\n" + report.native();
    if (!copied) guidance += L"\r\n部分日志未能复制，原日志在：\r\n" + session.native();
    MessageBoxW(window, guidance.c_str(), L"崩溃反馈", MB_OK | MB_ICONINFORMATION);
}

LRESULT CALLBACK Procedure(HWND handle, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(w) == Play) Start();
        if (LOWORD(w) == Logs && !Open((session.empty() ? mod : session).native()))
            MessageBoxW(handle, L"无法打开日志目录。", L"OpenPAL4", MB_OK);
        if (LOWORD(w) == Mail) Compose();
        if (LOWORD(w) == Changes && !Open((mod / L"CHANGELOG.txt").native()))
            MessageBoxW(handle, L"无法打开更新日志 mods\\openpal4\\CHANGELOG.txt。", L"OpenPAL4", MB_OK);
        if (LOWORD(w) == Credits && !Open((mod / L"CREDITS.txt").native()))
            MessageBoxW(handle, L"无法打开鸣谢文档 mods\\openpal4\\CREDITS.txt。", L"OpenPAL4", MB_OK);
        return 0;
    case WM_TIMER:
        PollGame();
        return 0;
    case WM_SIZE:
        if (output && w != SIZE_MINIMIZED)
            MoveWindow(output, 12, OutputTop, LOWORD(l) - 24, HIWORD(l) - OutputTop - 12, TRUE);
        return 0;
    case WM_DESTROY:
        if (game) CloseHandle(game);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(handle, message, w, l);
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int show) {
    wchar_t path[32768]{};
    const auto length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length == ARRAYSIZE(path)) return 1;
    root = fs::path(path).parent_path();
    mod = root / L"mods/openpal4";
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = Procedure;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    cls.lpszClassName = L"OpenPAL4Launcher";
    if (!RegisterClassW(&cls)) return 1;
    window = CreateWindowW(cls.lpszClassName, L"OpenPAL4 RmlUI 启动器",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 675, 440, nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    const auto control = [&](const wchar_t* type, const wchar_t* label, DWORD style,
                             int x, int y, int width, int height, int id) {
        auto item = CreateWindowExW(id == 0 ? WS_EX_CLIENTEDGE : 0, type, label,
            WS_CHILD | WS_VISIBLE | style, x, y, width, height, window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        SendMessageW(item, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        return item;
    };
    play = control(L"BUTTON", L"启动游戏", BS_PUSHBUTTON, 12, 12, 130, 30, Play);
    control(L"BUTTON", L"打开日志目录", BS_PUSHBUTTON, 152, 12, 132, 30, Logs);
    mail = control(L"BUTTON", L"邮件提交崩溃报告", BS_PUSHBUTTON, 294, 12, 162, 30, Mail);
    control(L"BUTTON", L"更新日志", BS_PUSHBUTTON, 466, 12, 82, 30, Changes);
    control(L"BUTTON", L"鸣谢", BS_PUSHBUTTON, 558, 12, 86, 30, Credits);
    const auto version = std::wstring(L"OpenPAL4 RmlUI 版本 ") + openpal4::release::Version;
    control(L"STATIC", version.c_str(), SS_LEFT, 12, 52, 632, 18, 105);
    wchar_t system[MAX_PATH]{};
    GetSystemDirectoryW(system, MAX_PATH);
    const auto richEdit = LoadLibraryW((fs::path(system) / L"msftedit.dll").c_str());
    constexpr DWORD outputStyle = ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                                  ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL;
    if (richEdit) {
        output = control(MSFTEDIT_CLASS, L"", outputStyle, 12, OutputTop, 632, 308, 0);
        coloredOutput = output != nullptr;
    }
    if (!output) output = control(L"EDIT", L"", outputStyle, 12, OutputTop, 632, 308, 0);
    EnableWindow(mail, FALSE);
    CheckFiles();
    ShowWindow(window, show);
    if (std::wstring(args) == L"--start") Start();
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
