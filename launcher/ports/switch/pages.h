#pragma once
#include "launcher/core/flow/launcher_flow.h"
#include "launcher/ui/i18n_generated.h"
#include "screen.h"
#include "launcher_tap.h"
#include "cnb_qr.h"
#include <string>

namespace pal4::switch_game {
inline void Header(Screen &s, int themeMode, bool themeFocused) {
    s.rect(0, 0, W, H, s.colors.background);
    s.text(ui::titleBox.x, ui::titleBox.y, launcher::i18n::Tr("home.title"), 42, s.colors.text, LanguageBox.x - ui::titleBox.x - 12);
    s.text(ui::disclaimerBox.x, ui::disclaimerBox.y, launcher::i18n::Tr("home.disclaimer"), 21, s.colors.muted);
    // Use the same two independent build inputs as About and the OTA manifest.
    constexpr auto v = ui::versionBox;
    static const auto versions = ui::homeVersions(PAL4_CORE_VERSION, "Switch", PAL4_SWITCH_VERSION);
    const auto &[core, port] = versions;
    int size = 21;
    while (size > 12 && std::max(s.measure(core,size),s.measure(port,size)) > v.w) --size;
    const int x = v.x + v.w - std::max(s.measure(core,size),s.measure(port,size));
    s.text(x, v.y, core, size, s.colors.muted, v.w);
    s.text(x, v.y + v.h/2, port, size, s.colors.muted, v.w);
    s.themeButton(themeMode, themeFocused);
}

inline void Home(Screen &s, Item focus, Extras extras, const std::string &missing, std::string_view status) {
    namespace lang = pal4::launcher::i18n;
    s.button(LanguageBox, "L · " + std::string(lang::LocaleName(lang::ActiveLocale())));
    if (extras.update) {
        auto b = ui::updateBox;
        s.box(b, focus == Item::update ? s.colors.hover : s.colors.primary, s.colors.accent, focus == Item::update ? 4 : 1);
        const auto arrow = focus == Item::update ? s.colors.onHover : s.colors.onPrimary;
        int x = b.x + b.w / 2, y = b.y + b.h / 2;
        s.rect(x-2,y-18,4,26,arrow);
        for (int i = 0; i < 12; ++i) {
            s.rect(x-i-2,y+6-i,4,4,arrow);
            s.rect(x+i-2,y+6-i,4,4,arrow);
        }
        s.rect(x-16,y+15,32,4,arrow);
    }
    for (const auto &item : ui::homeItems) {
        const auto b = item.box;
        static constexpr const char *keys[] = {"home.play", "home.settings", nullptr, "home.about", "home.help", "home.exit"};
        const auto key = keys[ui::homeIndex(item.action)];
        const auto title = key ? lang::Tr(key) : std::string_view(item.title);
        const bool selected = focus == Item(ui::homeIndex(item.action));
        if (item.footer) {
            s.button(b, title, selected);
            continue;
        }
        const auto ink = selected ? s.colors.onPrimary : s.colors.text;
        s.box(b, selected ? s.colors.primary : s.colors.panel, selected ? s.colors.accent : s.colors.border, selected ? 3 : 2);
        const bool data = item.action == ui::HomeAction::Data;
        s.text(b.x+28, b.y+16, title, 30, ink);
        s.text(b.x+29, b.y+63, data ? "从 SD 卡导入，或使用局域网共享" : lang::Tr(item.action == ui::HomeAction::Play ? "home.card_hint.play" : "home.card_hint.settings"), 20, selected ? ink : s.colors.muted);
        if (selected) s.text(b.x+b.w-60, b.y+37, "A", 25, ink);
        if (!data) continue;
        const std::string readiness = "SD 卡  ·  " + (missing.empty() ? std::string("游戏数据已就绪") : missing);
        const int limit = b.w - 486;
        const int width = std::min(limit, s.measure(readiness, 21));
        s.text(b.x+b.w-93-width, b.y+(width == limit ? 25 : 42), readiness, 21,
               selected ? ink : missing.empty() ? s.colors.accent : s.colors.warning, width, 2);
        if (!selected) for (int n=0;n<12;++n) {
            s.rect(b.x+b.w-52+n,b.y+b.h/2-12+n,4,2,s.colors.muted);
            s.rect(b.x+b.w-52+n,b.y+b.h/2+11-n,4,2,s.colors.muted);
        }
    }
    const auto panel = ui::statusBox;
    s.box(panel, s.colors.panel, s.colors.border);
    s.text(panel.x+24, panel.y+22, status.empty() ? "A 确认     B 返回     X 检查更新" : status,
           20, s.colors.muted, panel.w-260);
    s.text(panel.x+panel.w-210, panel.y+22, "点击查看使用帮助", 20, s.colors.accent);
    if (extras.crash) {
        const auto c = ui::crashBox;
        const auto tint = ui::warningFill(s.colors, armTicksToNs(armGetSystemTick()) / 1000000);
        s.box(c, tint, s.colors.warning, focus == Item::crash ? 4 : 1);
        s.text(c.x+28, c.y+23, pal4::launcher::i18n::Tr("home.upload"), 25, s.colors.warning);
        s.text(c.x+265, c.y+27, pal4::launcher::i18n::Tr("win.crash.banner"), 20, s.colors.text);
        if (focus == Item::crash) s.text(c.x+c.w-58,c.y+22,"A",25,s.colors.warning);
    }
}

inline void ManageData(Screen &s, int index) {
    s.text(72, 145, ui::dataManager, 30, s.colors.text);
    for (int i = 0; i < ManageCount; ++i) {
        const bool sharing = ManageItem(i) == Item::lan;
        const auto b = ImportChoice(i);
        const bool selected = index == i;
        s.box(b, selected ? s.colors.primary : s.colors.panel, selected ? s.colors.accent : s.colors.border, selected ? 3 : 2);
        s.text(b.x+28, b.y+16, sharing ? "局域网共享" : ui::dataChoices[i].title, 27, selected ? s.colors.onPrimary : s.colors.text);
        s.text(b.x+28, b.y+58, sharing ? "发现并配对设备，下载游戏数据，自动同步存档" : ui::dataChoices[i].hint,
               20, selected ? s.colors.onPrimary : s.colors.muted);
        if (selected) s.text(b.x+b.w-60, b.y+37, "A", 25, s.colors.onPrimary);
    }
    s.text(72, 594, "本地导入请将文件放在 SD 卡根目录或 switch 目录。默认保留已有存档。", 20, s.colors.muted);
    s.text(72, 646, "上下选择   A 确认", 22, s.colors.muted);
    s.button(Back, "B 返回");
}

inline void Progress(Screen &s, const launcher::View &view, std::string_view status) {
    namespace i18n = pal4::launcher::i18n;
    const auto pct = view.total ? std::min<std::uint64_t>(100, view.done*100/view.total) : 0;
    s.text(72, 206, view.phase == launcher::Phase::Importing ? i18n::Tr("switch.importing") : i18n::Tr("switch.downloading"), 30, s.colors.text);
    s.text(72, 287, std::to_string(pct) + "%     " + std::to_string(view.done/1024) + " / " +
           std::to_string(view.total/1024) + " KiB", 23, s.colors.accent);
    s.rect(72, 348, 1136, 12, s.colors.border);
    s.rect(72, 348, int(1136*pct/100), 12, s.colors.accent);
    s.text(72, 400, status, 21, s.colors.muted);
    s.button(Back, i18n::Tr("switch.cancel_hint"));
}

inline bool InfoPage(Screen &s, Page page, const launcher::Update &update, int scroll) {
    namespace i18n = pal4::launcher::i18n;
    const bool details = page == Page::details;
    const bool help = page == Page::help;
    s.text(72, 150, details ? i18n::Trf("switch.update_title", {update.version, std::to_string(update.size/1024)})
                            : help ? i18n::Tr("home.help") : i18n::Tr("home.about"), 27, s.colors.accent);
    std::string copy = details ? (update.notes.empty() ? std::string(i18n::Tr("win.no_notes")) : update.notes)
                              : help ? std::string(i18n::Tr("home.help_text")) : i18n::AboutText();
    const bool about = page == Page::about;
    if (about) {
        s.text(180, 155, i18n::Trf("switch.about_meta", {PAL4_CORE_VERSION, PAL4_SWITCH_VERSION, PAL4_BUILD_DAY, PAL4_BUILD_REV}), 20, s.colors.muted, 1028);
        constexpr int x = 968, y = 221, scale = 6, margin = 4;
        constexpr int side = (29 + 2 * margin) * scale;
        s.rect(x, y, side, side, 0xffffff);
        for (int row = 0; row < 29; ++row)
            for (int col = 0; col < 29; ++col)
                if ((cnbQr[row] >> col) & 1u)
                    s.rect(x + (margin + col) * scale, y + (margin + row) * scale, scale, scale, 0);
        s.text(x + 30, y + side + 18, "CNB 项目主页", 22, s.colors.accent);
    }
    const bool more = s.text(72, 207, copy, 22, s.colors.text, about ? 864 : 1136, 12, scroll);
    if (help && !scroll) s.text(72, 504, i18n::Tr("switch.sd_help"), 21, s.colors.accent);
    if (details) s.button(Accept, i18n::Tr("switch.download_btn"), true);
    if (scroll) s.button(Prev, launcher::i18n::Tr("switch.prev"));
    if (more) s.button(Next, launcher::i18n::Tr("switch.next"));
    s.button(Back, launcher::i18n::Tr("switch.back_btn"));
    return more;
}

inline void Options(Screen &s, Page page, std::string_view packagePath, bool option,
                    bool multiple, bool uploading) {
    if (Files(page)) {
        const bool saves = page == Page::saves;
        s.text(72, 150, launcher::i18n::Tr(saves ? "home.import_saves" : "home.import_data"), 27, s.colors.accent);
        if (packagePath.empty()) {
            s.text(72, 215, launcher::i18n::Trf("switch.no_file", {saves ? ".pal4save" : ".pal4data"}), 22, s.colors.text);
            s.text(72, 280, launcher::i18n::Tr("switch.where"), 21, s.colors.muted);
        } else {
            s.text(72, 211, packagePath, 21, s.colors.text, 1136, 2);
            s.button(Option, launcher::i18n::Trf("switch.option", {option ? "[x]" : "[ ]",
                launcher::i18n::Tr(saves ? "switch.replace" : "switch.with_saves")}));
            if (multiple) {
                s.button(Prev, launcher::i18n::Tr("switch.prev_file"));
                s.button(Next, launcher::i18n::Tr("switch.next_file"));
            }
            s.button(Accept, launcher::i18n::Tr("switch.import"), true);
        }
    } else if (page == Page::install) {
        s.text(72, 150, launcher::i18n::Tr("switch.verified"), 27, s.colors.accent);
        s.button(Accept, launcher::i18n::Tr("switch.restart"), true);
    } else if (page == Page::replace) {
        s.text(72, 150, launcher::i18n::Tr("switch.confirm"), 27, s.colors.warning);
        s.text(72, 215, launcher::i18n::Tr("switch.backup"), 21, s.colors.text);
        s.text(72, 285, packagePath, 20, s.colors.text, 1136, 6);
        s.button(Replace, launcher::i18n::Tr("switch.confirm_backup"), true);
    } else if (page == Page::crash) {
        s.text(72, 150, launcher::i18n::Tr("home.upload"), 27, s.colors.warning);
        s.text(72, 215, launcher::i18n::Tr("switch.crash_info"), 22, s.colors.text);
        s.text(72, 264, launcher::i18n::Tr("switch.crash_privacy"), 21, s.colors.muted);
        if (uploading) {
            s.text(72, 330, launcher::i18n::Tr("win.status.uploading"), 22, s.colors.accent);
            return;
        }
        s.button(Accept, launcher::i18n::Tr("switch.upload"), true);
    }
    s.button(Back, launcher::i18n::Tr("switch.back_btn"));
}
} // namespace pal4::switch_game
