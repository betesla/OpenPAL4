#pragma once
#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::rmlui::detail {
struct CustomFontFace {std::string file,family;};
inline std::vector<CustomFontFace> ParseCustomFontCatalog(const std::string& text){
    std::vector<CustomFontFace> result;std::set<std::string> families;
    std::istringstream input(text);std::string line;
    while(std::getline(input,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty())continue;
        const auto tab=line.find('\t');
        if(tab==line.npos||!tab||tab+1==line.size()||line.find('\t',tab+1)!=line.npos)
            throw std::runtime_error("invalid custom font catalog row");
        CustomFontFace face{line.substr(0,tab),line.substr(tab+1)};
        const auto valid_family=[](unsigned char c){return std::isalnum(c)||c=='-'||c=='_';};
        if(!std::all_of(face.family.begin(),face.family.end(),valid_family)||!families.insert(face.family).second)
            throw std::runtime_error("invalid or duplicate custom font family");
        if(!face.file.starts_with("fonts/")||face.file.find_first_of("\\:\r\n")!=face.file.npos)
            throw std::runtime_error("custom font must be an installed relative fonts member");
        std::istringstream parts(face.file);std::string part;
        while(std::getline(parts,part,'/'))if(part.empty()||part=="."||part=="..")
            throw std::runtime_error("invalid custom font member path");
        const auto dot=face.file.find_last_of('.');
        if(dot==face.file.npos)throw std::runtime_error("unsupported custom font member type");
        auto extension=face.file.substr(dot);
        std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});
        if(extension!=".ttf"&&extension!=".ttc"&&extension!=".otf")
            throw std::runtime_error("unsupported custom font member type");
        result.push_back(std::move(face));
    }
    return result;
}
}
