#pragma once
#include "ui/game/ui_i18n.h"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pal4::sdl_game {
inline portable::i18n::Locale InitialLanguage(const std::filesystem::path& root,
                                              std::string_view argument, const char* environment) {
    using namespace portable::i18n;
    if(!argument.empty())return ParseLocale(argument);
    if(environment && *environment)return ParseLocale(environment);
    if(!root.empty()){
        std::ifstream file(root/"pal4-language.cfg");
        std::string code;
        file.width(16);
        if(file>>code && LocaleCode(ParseLocale(code))==code)return ParseLocale(code);
    }
    return Locale::ZhCn;
}

inline void SaveLanguagePreference(const std::filesystem::path& root,portable::i18n::Locale locale){
    if(root.empty())throw std::runtime_error("missing language settings directory");
    std::filesystem::create_directories(root);
    const auto path=root/"pal4-language.cfg";
    auto temp=path;temp+=".tmp";
    std::ofstream file(temp,std::ios::trunc);
    file<<LocaleCode(locale)<<'\n';
    file.close();
    if(!file)throw std::runtime_error("cannot write language settings");
    std::filesystem::rename(temp,path);
}

inline std::string LanguageResource(portable::i18n::Locale locale){
    // VFS lock keys are lower-case, independent of the archive member name.
    std::string key="vfs/locales/"+std::string(LocaleCode(locale))+"/ui.json";
    for(auto& c:key)if(c>='A' && c<='Z')c=char(c-'A'+'a');
    return key;
}
} // namespace pal4::sdl_game
