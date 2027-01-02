#pragma once
#include "launcher/core/flow/launcher_flow.h"
#include "launcher/ui/i18n_generated.h"
#include "screen.h"
#include "gitee_qr.h"
#include <string>

namespace pal4::switch_game {
inline void Header(Screen &s, std::string_view version, int themeMode, bool themeFocused) {
    namespace i18n = pal4::launcher::i18n;
    s.rect(0, 0, W, H, s.colors.background);
    s.text(ui::titleBox.x, ui::titleBox.y, i18n::Tr("home.title"), 42, s.colors.text, LanguageBox.x - ui::titleBox.x - 12);
    s.text(ui::disclaimerBox.x, ui::disclaimerBox.y, i18n::Tr("home.disclaimer"), 21, s.colors.muted);
    auto v = ui::versionBox;
    s.text(v.x + v.w - s.measure(version, 24), v.y + 10, version, 24, s.colors.accent, v.w);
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
    static constexpr const char *kCardTitles[] = {"home.play", "home.settings", "home.import_data", "home.import_saves"};
    static constexpr const char *kCardHints[] = {"home.card_hint.play", "home.card_hint.settings", "home.card_hint.import_data", "home.card_hint.import_saves"};
    static constexpr const char *kFooterKeys[] = {"home.about", "home.help", "home.exit"};
    for (int i = 0; i < 4; ++i) {
        auto b = ui::card(i);
        const bool selected = focus == Item(i);
        s.box(b, selected ? s.colors.primary : s.colors.panel, selected ? s.colors.accent : s.colors.border, selected ? 3 : 2);
        s.text(b.x+28, b.y+16, pal4::launcher::i18n::Tr(kCardTitles[i]), 30, selected ? s.colors.onPrimary : s.colors.text);
        s.text(b.x+29, b.y+63, pal4::launcher::i18n::Tr(kCardHints[i]), 20, selected ? s.colors.onPrimary : s.colors.muted);
        if (selected) s.text(b.x+b.w-60, b.y+37, "A", 25, s.colors.onPrimary);
    }
    const auto data = ui::statusBox;
    const auto& localizedMissing = missing;
    s.text(data.x, data.y, missing.empty() ? pal4::launcher::i18n::Tr("import.ready") : localizedMissing, 20,
           missing.empty() ? s.colors.accent : s.colors.warning, data.w);
    if (!missing.empty() && s.measure(localizedMissing, 20) < data.w - 280)
        s.text(data.x+data.w-255, data.y, pal4::launcher::i18n::Tr("switch.first_use_help"), 20, s.colors.accent);
    s.text(data.x, data.y+34, status.empty() ? pal4::launcher::i18n::Tr("switch.controls_hint") : status,
           18, s.colors.muted, data.w);
    if (extras.crash) {
        const auto c = ui::crashBox;
        const auto tint = ui::warningFill(s.colors, armTicksToNs(armGetSystemTick()) / 1000000);
        s.box(c, tint, s.colors.warning, focus == Item::crash ? 4 : 1);
        s.text(c.x+28, c.y+23, pal4::launcher::i18n::Tr("home.upload"), 25, s.colors.warning);
        s.text(c.x+265, c.y+27, pal4::launcher::i18n::Tr("win.crash.banner"), 20, s.colors.text);
        if (focus == Item::crash) s.text(c.x+c.w-58,c.y+22,"A",25,s.colors.warning);
    }
    for (int i = 0; i < 3; ++i)
        s.button(ui::footer(i), pal4::launcher::i18n::Tr(kFooterKeys[i]), focus == Item(i+4));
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
                if ((giteeQr[row] >> col) & 1u)
                    s.rect(x + (margin + col) * scale, y + (margin + row) * scale, scale, scale, 0);
        s.text(x + 30, y + side + 18, i18n::Tr("switch.gitee_home"), 22, s.colors.accent);
    }
    const bool more = s.text(72, 207, copy, 22, s.colors.text, about ? 864 : 1136, 12, scroll);
    if (help && !scroll) s.text(72, 504, i18n::Tr("switch.sd_help"), 21, s.colors.accent);
    if (details) s.button(Accept, i18n::Tr("switch.download_btn"), true);
    if (scroll) s.button(Prev, launcher::i18n::Tr("switch.prev"));
    if (more) s.button(Next, launcher::i18n::Tr("switch.next"));
    s.button(Back, launcher::i18n::Tr("switch.back_btn"));
    return more;
}

inline void Options(Screen &s, Page page, std::string_view filename, bool option, bool performance,
                    bool multiple, bool uploading) {
    if (Files(page)) {
        const bool saves = page == Page::saves;
        s.text(72, 150, launcher::i18n::Tr(saves ? "home.import_saves" : "home.import_data"), 27, s.colors.accent);
        if (filename.empty()) {
            s.text(72, 215, launcher::i18n::Trf("switch.no_file", {saves ? ".pal4save" : ".pal4data"}), 22, s.colors.text);
            s.text(72, 280, launcher::i18n::Tr("switch.where"), 21, s.colors.muted);
        } else {
            s.text(72, 211, filename, 21, s.colors.text, 1136, 2);
            s.button(Option, launcher::i18n::Trf("switch.option", {option ? "[x]" : "[ ]",
                launcher::i18n::Tr(saves ? "switch.replace" : "switch.with_saves")}));
            if (multiple) {
                s.button(Prev, launcher::i18n::Tr("switch.prev_file"));
                s.button(Next, launcher::i18n::Tr("switch.next_file"));
            }
            s.button(Accept, launcher::i18n::Tr("switch.import"), true);
        }
    } else if (page == Page::settings) {
        s.text(72, 150, launcher::i18n::Tr("switch.graphics"), 27, s.colors.accent);
        s.button(Quality, performance ? launcher::i18n::Tr("switch.performance") : launcher::i18n::Tr("switch.quality"), true);
        s.text(72, 310, launcher::i18n::Tr("switch.graphics_hint"), 20, s.colors.muted);
    } else if (page == Page::install) {
        s.text(72, 150, launcher::i18n::Tr("switch.verified"), 27, s.colors.accent);
        s.button(Accept, launcher::i18n::Tr("switch.restart"), true);
    } else if (page == Page::replace) {
        s.text(72, 150, launcher::i18n::Tr("switch.confirm"), 27, s.colors.warning);
        s.text(72, 215, launcher::i18n::Tr("switch.backup"), 21, s.colors.text);
        s.text(72, 285, filename, 20, s.colors.text, 1136, 3);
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
