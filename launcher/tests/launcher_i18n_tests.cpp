#include "launcher/ui/import_error.h"
#include <cassert>
#include <iostream>
#include <string>

int main() {
    namespace i18n = pal4::launcher::i18n;
    static_assert(i18n::kLocaleCount == 5);
    static_assert(i18n::LocaleCode(i18n::Locale::ZhCn) == "zh-CN");
    static_assert(i18n::LocaleCode(i18n::Locale::ZhTw) == "zh-TW");
    static_assert(i18n::LocaleCode(i18n::Locale::EnUs) == "en-US");
    static_assert(i18n::LocaleCode(i18n::Locale::JaJp) == "ja-JP");
    static_assert(i18n::LocaleCode(i18n::Locale::ItIt) == "it-IT");

    assert(i18n::ParseLocale("zh-Hant") == i18n::Locale::ZhTw);
    assert(i18n::ParseLocale("zh_TW") == i18n::Locale::ZhTw);
    assert(i18n::ParseLocale("en") == i18n::Locale::EnUs);
    assert(i18n::ParseLocale("ja-JP") == i18n::Locale::JaJp);
    assert(i18n::ParseLocale("it") == i18n::Locale::ItIt);
    assert(i18n::ParseLocale("unknown") == i18n::Locale::ZhCn);

    assert(i18n::NextLocale(i18n::Locale::ItIt) == i18n::Locale::ZhCn);

    for (const auto &entry : i18n::kEntries) {
        for (int i = 0; i < i18n::kLocaleCount; ++i) {
            const auto loc = static_cast<i18n::Locale>(i);
            const auto val = i18n::Tr(loc, entry.key);
            assert(!val.empty());
            assert(val != entry.key);
        }
    }

    assert(i18n::Tr(i18n::Locale::ZhCn, "home.play") == "启动游戏");
    assert(i18n::Tr(i18n::Locale::ZhTw, "home.play") == "啟動遊戲");
    assert(i18n::Tr(i18n::Locale::EnUs, "home.play") == "Play");
    assert(i18n::Tr(i18n::Locale::JaJp, "home.play") == "ゲームを起動");
    assert(i18n::Tr(i18n::Locale::ItIt, "home.play") == "Avvia gioco");

    using pal4::launcher::ImportErrorCode;
    assert(i18n::ImportMessage({}).empty());
    const auto enErr = i18n::ImportMessage(
        {ImportErrorCode::MissingUiFile, "pal4.rcss"}, i18n::Locale::EnUs);
    assert(enErr.find("pal4.rcss") != std::string::npos);
    assert(enErr.find("missing or empty") != std::string::npos);

    const auto itMissing = i18n::ImportMessage({ImportErrorCode::MissingFolder, "script"}, i18n::Locale::ItIt);
    assert(itMissing == "Nel pacchetto manca la cartella gamedata/script");

    const auto jaCancel = i18n::ImportMessage(ImportErrorCode::Cancelled, i18n::Locale::JaJp);
    assert(jaCancel == "取込をキャンセルしました");

    const auto heading = i18n::Trf(i18n::Locale::EnUs, "win.about.heading",
                                   {"About", "0.1.38", "Windows(1.0.0)", "2027-01-01", "42ca3430"});
    assert(heading == "About · Core 0.1.38 · Windows(1.0.0) · Build 2027-01-01 · Git 42ca3430");

    std::cout << "launcher_i18n_tests PASSED (" << i18n::kEntries.size() << " keys x 5 locales)\n";
    return 0;
}
