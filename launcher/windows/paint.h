#pragma once
#include "launcher/ui/home.h"
#include <windows.h>
#include <string>

namespace pal4::sdl_game::windows {
namespace ui = pal4::launcher::ui;
enum Action {
    Play = 101,
    Settings,
    Browse,
    Import,
    About,
    Help,
    Exit,
    Version,
    Theme,
    Update,
    Crash,
    Github,
    Gitee,
    QQ,
    Back,
    Download,
    End
};
enum class Page { Home, About, Help, Update };
struct View {
    Page page{Page::Home};
    std::wstring status, path, version, report, heading;
    bool ready{}, uploading{}, uploaded{};
    int theme{};
    bool systemLight{true};
    const ui::Palette &Colors() const { return ui::palette(theme, systemLight); }
    int percent{-1};
    float scale{1};
};
class PaintSession {
    ULONG_PTR token{};

  public:
    PaintSession();
    ~PaintSession();
};
ui::Rect Bounds(Action id);
std::wstring Label(Action id, const View &view);
void PaintBackground(HDC dc, const View &view);
void PaintButton(HDC dc, const View &view, Action id, unsigned state, bool hover);
} // namespace pal4::sdl_game::windows
