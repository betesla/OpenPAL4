#include "ui/game/ui_i18n.h"
#include "app/sdl/language_store.h"
#include <chrono>
#include "ui/game/rich_text_layout.h"
#include <cassert>
#include <iostream>
#include <string>

int main() {
    namespace i18n = pal4::portable::i18n;
    static_assert(i18n::kLocaleCount == 5);
    namespace sdl = pal4::sdl_game;
    using i18n::Locale;
    const auto root = std::filesystem::temp_directory_path() /
        ("openpal4-language-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(sdl::InitialLanguage(root, "", nullptr) == Locale::ZhCn);
    sdl::SaveLanguagePreference(root, Locale::ItIt);
    assert(sdl::InitialLanguage(root, "", "") == Locale::ItIt);
    sdl::SaveLanguagePreference(root, Locale::JaJp);
    assert(sdl::InitialLanguage(root, "", nullptr) == Locale::JaJp);
    assert(sdl::InitialLanguage(root, "", "zh-TW") == Locale::ZhTw);
    assert(sdl::InitialLanguage(root, "en", "zh-TW") == Locale::EnUs);
    assert(sdl::LanguageResource(Locale::JaJp) == "vfs/locales/ja-jp/ui.json");
    std::filesystem::remove(root/"pal4-language.cfg");
    std::filesystem::remove(root);

    // 1. All keys across all 5 locales are non-empty and valid
    for (const auto &entry : i18n::detail::kEntries) {
        for (int i = 0; i < i18n::kLocaleCount; ++i) {
            const auto loc = static_cast<i18n::Locale>(i);
            const auto val = i18n::Tr(loc, entry.key);
            assert(!val.empty());
            assert(val != entry.key);
        }
    }

    // 2. Spot-check authoritative terminology
    assert(i18n::Tr(i18n::Locale::EnUs, "rml.main.new_game") == "New Game");
    assert(i18n::Tr(i18n::Locale::EnUs, "rml.stat.hp") == "HP");
    assert(i18n::Tr(i18n::Locale::EnUs, "rml.stat.tp") == "TP");
    assert(i18n::Tr(i18n::Locale::EnUs, "rml.stat.mp") == "MP");
    assert(i18n::Tr(i18n::Locale::JaJp, "rml.main.new_game") == "はじめから");
    assert(i18n::Tr(i18n::Locale::ItIt, "rml.main.new_game") == "Nuova partita");
    assert(i18n::Tr(i18n::Locale::ZhTw, "rml.system.save_game") == "儲存遊戲");

    // 3. Formatting placeholders
    const auto enConfirm = i18n::Trf(i18n::Locale::EnUs, "forge.confirm.enchant", {"Wood Sword", "Fire", "80"});
    assert(enConfirm == "Infuse \"Fire\" into \"Wood Sword\"?\nCost: 80");

    // 4. Runtime JSON overlay hot-swap (for .p4mod language packs)
    const std::size_t loaded = i18n::LoadRuntimeOverlayJson(
        i18n::Locale::ItIt, "\xef\xbb\xbf{\"rml.main.new_game\":\"Avvia Avventura\",\"custom.test\":\"Ciao!\"}");
    assert(loaded == 2);
    assert(i18n::Tr(i18n::Locale::ItIt, "rml.main.new_game") == "Avvia Avventura");
    assert(i18n::Tr(i18n::Locale::ItIt, "custom.test") == "Ciao!");
    for (auto bad : {R"({"x":"ok",)", R"({"x":"ok"} extra)", R"({"x":"a","x":"b"})", R"({"x":"\ud800"})"}) {
        assert(!i18n::LoadRuntimeOverlayJson(Locale::ItIt, bad));
        assert(i18n::Tr(Locale::ItIt, "x") == "x");
    }
    assert(i18n::LoadRuntimeOverlayJson(Locale::ZhCn, R"({"rml.main.new_game":"开篇"})") == 1);
    assert(i18n::TrZh(Locale::ZhCn, i18n::LookupBuiltin(Locale::ZhCn, "rml.main.new_game")) == "开篇");
    i18n::ClearRuntimeOverlay();
    assert(i18n::Tr(i18n::Locale::ItIt, "rml.main.new_game") == "Nuova partita");

    // 5. Japanese kinsoku line-start prohibition: っ and ー must not wrap to line start
    pal4::portable::DialogFontMetrics mono;
    mono.line_spacing = 12.f;
    mono.extent = [](std::u32string_view s) { return static_cast<float>(s.size()) * 10.f; };
    mono.character_at_pixel = [](std::u32string_view s, float px) {
        const auto n = static_cast<std::size_t>(px / 10.f);
        return n < s.size() ? n : s.size();
    };
    const auto lines = pal4::portable::LayoutRichText(U"あいうえおっかきく", mono, mono, 50.f, true, {}, {}, {});
    assert(lines.size() >= 2);
    assert(!lines[1].runs.empty() && lines[1].runs[0].text[0] != U'っ');

    const auto linesLong = pal4::portable::LayoutRichText(U"セーブデータロード", mono, mono, 60.f, true, {}, {}, {});
    assert(linesLong.size() >= 2);
    assert(!linesLong[1].runs.empty() && linesLong[1].runs[0].text[0] != U'ー');

    std::cout << "ui_i18n_tests PASSED (" << i18n::detail::kEntries.size() << " keys x 5 locales, overlay + JA kinsoku)\n";
    return 0;
}
