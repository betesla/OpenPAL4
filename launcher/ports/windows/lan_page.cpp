#include "lan_page.h"
#include "jobs.h"
#include <shlobj.h>
#include <commctrl.h>
#include <algorithm>
#include <stdexcept>

namespace pal4::sdl_game::windows {
namespace fs = std::filesystem;
namespace {
void TextIfChanged(HWND control, const std::wstring &text) {
    std::wstring old(GetWindowTextLengthW(control) + 1, L'\0');
    old.resize(GetWindowTextW(control, old.data(), static_cast<int>(old.size())));
    if (text != old)
        SetWindowTextW(control, text.c_str());
}
std::string Computer() {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1]{};
    DWORD count = MAX_COMPUTERNAME_LENGTH + 1;
    if (!GetComputerNameW(name, &count))
        return "Windows";
    const auto bytes = fs::path(name).u8string();
    return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}
} // namespace
launcher::DataLocations LanLocations(const fs::path &data) {
    const auto root = data.parent_path();
    if (root.empty() || _wcsicmp(data.filename().c_str(), L"gamedata") != 0)
        throw std::runtime_error("局域网共享需要选择名为 gamedata 的原版数据目录。");
    return {root, root / L"save"};
}
void LanPage::Create(HWND window, HFONT font, float scale) {
    owner = window;
    auto px = [scale](int n) { return static_cast<int>(n * scale + .5f); };
    auto add = [&](Id id, int x, int y, int width, int height, const wchar_t *label,
                   const wchar_t *kind = L"BUTTON", DWORD style = WS_TABSTOP | BS_OWNERDRAW) {
        auto child =
            CreateWindowExW(0, kind, label, WS_CHILD | style, px(x), px(y), px(width), px(height), owner,
                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
        if (!child)
            throw std::runtime_error("无法创建局域网共享控件");
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    };
    add(Enabled, 90, 257, 360, 56, L"局域网共享");
    add(Share, 90, 326, 360, 56, L"共享游戏数据");
    add(Automatic, 90, 395, 360, 56, L"自动同步存档");
    add(Address, 524, 268, 444, 32, L"", L"EDIT", WS_TABSTOP | ES_AUTOHSCROLL);
    SendMessageW(Control(Address), EM_SETLIMITTEXT, 15, 0);
    SendMessageW(Control(Address), EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"输入对方 IPv4 地址，留空自动搜索"));
    add(Discover, 993, 256, 193, 52, L"发现设备");
    add(Peers, 512, 330, 670, 240, L"", L"COMBOBOX",
        WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL | CBS_NOINTEGRALHEIGHT);
    SendMessageW(Control(Peers), CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), px(35));
    SendMessageW(Control(Peers), CB_SETITEMHEIGHT, 0, px(35));
    SendMessageW(Control(Peers), CB_SETCUEBANNER, 0, reinterpret_cast<LPARAM>(L"尚未发现设备"));
    add(Pair, 508, 395, 178, 56, L"发起配对");
    add(Forget, 508, 395, 178, 56, L"取消配对");
    add(Fetch, 698, 395, 238, 56, L"下载游戏数据");
    add(Sync, 948, 395, 238, 56, L"立即同步存档");
    add(Cancel, 1002, 514, 184, 56, L"取消任务");
    add(Reject, 391, 485, 236, 62, L"拒绝配对");
    add(Accept, 653, 485, 236, 62, L"号码一致，确认");
}
void LanPage::Bind(const fs::path &data) {
    service.reset();
    busy = false;
    requested = false;
    error.clear();
    display.destination = data.wstring();
    try {
        wchar_t local[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0, local)))
            throw std::runtime_error("无法获取当前用户的应用数据目录");
        service = std::make_unique<lan::Service>(LanLocations(data), fs::path(local) / L"OpenPAL4" / L"lan",
                                                 Computer());
    } catch (const std::exception &e) {
        error = Wide(e.what());
    }
}
void LanPage::Show(bool show) {
    visible = show;
    if (show)
        Render(service ? service->state() : lan::State{});
    else
        for (int i = Enabled; i < Last; ++i)
            ShowWindow(Control(i), SW_HIDE);
}
const lan::Peer *LanPage::Selection() const {
    const auto i = static_cast<size_t>(SendMessageW(Control(Peers), CB_GETCURSEL, 0, 0));
    return i < displayed.size() ? &displayed[i] : nullptr;
}
void LanPage::Render(const lan::State &state) {
    const bool pairing = !state.pairingCode.empty();
    const bool newRequest = pairing && state.pairingCode != shownCode;
    const bool dismissed = !pairing && !shownCode.empty();
    shownCode = state.pairingCode;
    const auto combo = Control(Peers);
    if (newRequest)
        SendMessageW(combo, CB_SHOWDROPDOWN, FALSE, 0);
    TextIfChanged(Control(Enabled), state.enabled ? L"局域网共享：开" : L"局域网共享：关");
    TextIfChanged(Control(Share), state.shareData ? L"共享游戏数据：开" : L"共享游戏数据：关");
    TextIfChanged(Control(Automatic), state.autoSync ? L"自动同步存档：开" : L"自动同步存档：关");
    if (!SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0) &&
        !std::equal(displayed.begin(), displayed.end(), state.peers.begin(), state.peers.end(),
                    [](const auto &a, const auto &b) {
                        return a.id == b.id && a.paired == b.paired && a.address == b.address &&
                               a.name == b.name;
                    })) {
        const auto previous = Selection() ? Selection()->id : std::string{};
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        displayed = state.peers;
        size_t selected = 0;
        for (size_t i = 0; i < displayed.size(); ++i) {
            const auto &peer = displayed[i];
            auto line = Wide(peer.name) + L"    " + Wide(peer.address) +
                        (peer.paired ? L"    已配对" : L"    未配对");
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
            if (peer.id == previous)
                selected = i;
        }
        SendMessageW(combo, CB_SETCURSEL, selected, 0);
    }
    const auto peer = Selection();
    const bool available = state.enabled && !state.busy;
    EnableWindow(Control(Enabled), service && !state.busy);
    for (int id = Share; id <= Peers; ++id)
        EnableWindow(Control(id), available);
    EnableWindow(Control(Pair), available && peer && !peer->paired);
    for (int id = Fetch; id <= Forget; ++id)
        EnableWindow(Control(id), available && peer && peer->paired);
    EnableWindow(Control(Cancel), state.busy);
    LanDisplay next;
    next.local = Wide(state.name) + (state.address.empty() ? L"" : L"    ·    " + Wide(state.address));
    next.destination = display.destination;
    next.name = Wide(state.pairingName);
    next.code = Wide(shownCode);
    next.enabled = state.enabled;
    next.share = state.shareData;
    next.automatic = state.autoSync;
    next.busy = state.busy;
    next.paired = peer && peer->paired;
    next.count = displayed.size();
    next.failed = !error.empty();
    next.status = next.failed ? error : Wide(state.message);
    if (next.status.empty())
        next.status = !next.enabled ? L"开启局域网共享，即可在同一网络内发现设备。"
                      : !peer       ? L"请在另一台设备上也打开启动器并开启共享，然后点击「发现设备」。"
                      : next.paired ? L"下载前，请让对方开启「共享游戏数据」。"
                                    : L"核对两台设备上的六位号码后，即可配对。";
    if (state.busy && state.total)
        next.percent = static_cast<int>(100.0 * (std::min)(state.done, state.total) / state.total);
    if (display != next) {
        display = std::move(next);
        if (visible) {
            InvalidateRect(owner, nullptr, FALSE);
            for (int i = Enabled; i < Last; ++i)
                InvalidateRect(Control(i), nullptr, FALSE);
        }
    }
    if (!visible)
        return;
    for (int i = Enabled; i < Last; ++i) {
        const bool show = pairing       ? i == Reject || i == Accept
                          : i == Pair   ? !display.paired
                          : i == Forget ? display.paired
                          : i == Cancel ? state.busy
                                        : i < Reject;
        const auto control = Control(i);
        if (bool(GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) != show)
            ShowWindow(control, show ? SW_SHOWNA : SW_HIDE);
    }
    if (newRequest)
        SetFocus(Control(Reject));
    else if (dismissed)
        SetFocus(Control(state.busy ? Cancel : Enabled));
}
bool LanPage::Poll() {
    if (!service)
        return false;
    const auto state = service->state();
    const bool refresh = busy && !state.busy;
    busy = state.busy;
    requested = !state.pairingCode.empty();
    if (visible)
        Render(state);
    return refresh;
}
void LanPage::Command(int id) {
    if (!visible || !service || !IsWindowEnabled(Control(id)))
        return;
    const auto state = service->state();
    if (id == Accept || id == Reject) {
        if (!shownCode.empty() && state.pairingCode == shownCode)
            service->confirm(id == Accept, shownCode);
    } else if (!shownCode.empty() || !state.pairingCode.empty()) {
        return;
    } else if (id == Cancel)
        service->cancel();
    else if (!state.busy) {
        if (id == Enabled)
            service->configure(!state.enabled, state.shareData, state.autoSync);
        else if (id == Share)
            service->configure(true, !state.shareData, state.autoSync);
        else if (id == Automatic)
            service->configure(true, state.shareData, !state.autoSync);
        else if (id == Discover) {
            wchar_t ip[16]{};
            GetWindowTextW(Control(Address), ip, 16);
            std::string address;
            for (auto c : ip) {
                if (!c)
                    break;
                if ((c < L'0' || c > L'9') && c != L'.')
                    throw std::runtime_error("请输入 IPv4 地址，或留空自动发现。");
                address.push_back(static_cast<char>(c));
            }
            service->discover(address);
        } else if (auto peer = Selection()) {
            const auto key = peer->id;
            if (id == Pair)
                service->pair(key);
            else if (id == Sync)
                service->sync(key);
            else if (id == Fetch) {
                service->fetchData(key);
                busy = true; // a small transfer can finish before the next timer
            } else if (id == Forget &&
                       MessageBoxW(owner, (L"取消与 " + Wide(peer->name) + L" 的配对？").c_str(),
                                   L"局域网共享", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES)
                service->forget(key);
        }
    }
    Render(service->state());
}
} // namespace pal4::sdl_game::windows
