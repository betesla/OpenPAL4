#pragma once
#include "ui/game/tutorial_assets.h"
#include <RmlUi/Core.h>
#include "ui/game/source_font_metrics.h"
#include <map>
#include <memory>

namespace pal4::rmlui {
// Only the host which registered the faces owns this catalog. RmlUi borrows
// these buffers through Shutdown. Views obtain a stable, read-only reference
// for FreeType rather than extracting a multi-MiB face for every control.
class OriginalFontSources {
public:
    using Bytes=std::vector<std::uint8_t>;
    using Source=std::shared_ptr<const Bytes>;
    Source Register(portable::DialogAssets& assets,const std::string& member){
        if(auto it=faces_.find(member);it!=faces_.end())return it->second;
        auto data=std::make_shared<const Bytes>(assets.Read(member));
        faces_.emplace(member,data);
        return data;
    }
    Source Find(const std::string& member)const{
        const auto it=faces_.find(member);
        return it==faces_.end()?nullptr:it->second;
    }
    // Converted metrics files contain thousands of glyphs. Share by resolved
    // catalog member (including asset root), not by the control or font alias.
    using Metrics=std::shared_ptr<const portable::SourceFontMetrics>;
    static Metrics LoadMetrics(const std::string& path){
        auto* host=dynamic_cast<OriginalFontSources*>(Rml::GetSystemInterface());
        if(host){
            const auto it=host->metrics_.find(path);
            if(it!=host->metrics_.end())return it->second;
        }
        std::string xml;
        if(!Rml::GetFileInterface()->LoadFile(path,xml))throw std::runtime_error("missing source font metrics member");
        auto result=std::make_shared<const portable::SourceFontMetrics>(portable::ParseSourceFontMetrics(xml));
        if(host)host->metrics_.emplace(path,result);
        return result;
    }
    void Clear(){faces_.clear();metrics_.clear();}
private:
    std::map<std::string,Source> faces_;
    std::map<std::string,Metrics> metrics_;
};

inline OriginalFontSources::Source OriginalFontSource(portable::DialogAssets& assets,std::string_view name){
    if(const auto* fonts=dynamic_cast<const OriginalFontSources*>(Rml::GetSystemInterface())){
        const auto font=assets.DynamicFont(name);
        if(auto source=fonts->Find(font.member))return source;
        return std::make_shared<const OriginalFontSources::Bytes>(assets.Read(font.member));
    }
    return std::make_shared<const OriginalFontSources::Bytes>(portable::ReadTutorialFont(assets,name));
}
}
