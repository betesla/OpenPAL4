#pragma once
#include "app/mods/content_provider.h"
#include "app/sdl/language_store.h"
#include <iostream>

namespace pal4::sdl_game {
// Also exercised by the headless host with the same signed content provider.
inline void LoadSignedLanguagePack(portable::i18n::Locale language) {
    namespace lang = portable::i18n;
    lang::ClearRuntimeOverlay();
    try {
        if (const auto file = mods::GetContent(LanguageResource(language))) {
            if (file->author.empty() || !lang::LoadRuntimeOverlayJson(language, file->text))
                std::clog << "invalid language pack: " << lang::LocaleCode(language) << '\n';
        }
    } catch (const std::exception&) {
        std::clog << "language pack unavailable: " << lang::LocaleCode(language) << '\n';
    }
    lang::SetActiveLocale(language);
}
} // namespace pal4::sdl_game
