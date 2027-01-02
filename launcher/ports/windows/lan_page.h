#pragma once
#include "launcher/core/lan/service.h"
#include <windows.h>

namespace pal4::sdl_game::windows {
namespace lan = launcher::lan;
launcher::DataLocations LanLocations(const std::filesystem::path &data);
struct LanDisplay {
    std::wstring local, status, destination, name, code;
    bool enabled{}, share{}, automatic{}, busy{}, paired{}, failed{};
    int percent{-1};
    size_t count{};
    bool operator==(const LanDisplay &) const = default;
};
struct LanPage {
    enum Id {
        Enabled = 320,
        Share,
        Automatic,
        Address,
        Discover,
        Peers,
        Pair,
        Fetch,
        Sync,
        Forget,
        Cancel,
        Reject,
        Accept,
        Last
    };
    HWND owner{};
    std::unique_ptr<lan::Service> service;
    std::wstring error;
    std::vector<lan::Peer> displayed;
    LanDisplay display;
    std::string shownCode;
    bool visible{}, requested{}, busy{};
    void Create(HWND window, HFONT font, float scale);
    void Bind(const std::filesystem::path &data);
    void Show(bool show);
    bool Poll(); // refresh launch readiness after a transfer
    void Command(int id);
    void Render(const lan::State &state);
    HWND Control(int id) const { return GetDlgItem(owner, id); }
    const lan::Peer *Selection() const;
};
} // namespace pal4::sdl_game::windows
