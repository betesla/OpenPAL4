#include "ui/game/source_font_metrics.h"
#include <tinyxml.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
namespace pal4::portable {
namespace {
void Require(bool ok){if(!ok)throw std::invalid_argument("invalid source font metrics");}
float Number(const TiXmlElement& node,const char* name){const auto* text=node.Attribute(name);Require(text);std::size_t end{};const auto value=std::stof(text,&end);Require(end==std::string_view(text).size()&&std::isfinite(value)&&std::abs(value)<=32768);return value;}
}
SourceFontMetrics ParseSourceFontMetrics(std::string_view xml){
    Require(!xml.empty()&&xml.size()<16*1024*1024&&xml.find('\0')==xml.npos);
    TiXmlDocument doc;doc.Parse(std::string(xml).c_str(),nullptr,TIXML_ENCODING_UTF8);
    const auto* root=doc.RootElement();Require(!doc.Error()&&root&&std::string_view(root->Value())=="SourceFontMetrics");
    Require(root->Attribute("Version")&&std::string_view(root->Attribute("Version"))=="1");
    SourceFontMetrics out;const auto size=Number(*root,"Size");Require(size>0&&size<128&&std::floor(size)==size);out.size=int(size);
    out.line_spacing=Number(*root,"LineSpacing");Require(out.line_spacing>0);
    if(root->Attribute("Baseline")){out.has_baseline=true;out.baseline=Number(*root,"Baseline");Require(out.baseline>=0);}
    for(auto* node=root->FirstChildElement("Glyph");node;node=node->NextSiblingElement("Glyph")){
        const auto* text=node->Attribute("Codepoint");Require(text);std::size_t end{};const auto code=std::stoul(text,&end);
        Require(end==std::string_view(text).size()&&code<=0x10ffff&&(code<0xd800||code>0xdfff));
        const SourceGlyphMetric glyph{Number(*node,"Advance"),Number(*node,"Right")};Require(glyph.advance>=0);
        Require(out.glyphs.emplace(char32_t(code),glyph).second);
    }
    Require(!out.glyphs.empty());return out;
}
float SourceFontMetrics::TextExtent(std::u32string_view text)const{float advance{},right{};for(auto code:text)if(auto i=glyphs.find(code);i!=glyphs.end()){right=std::max(right,advance+i->second.right);advance+=i->second.advance;}return std::max(right,advance);}
float SourceFontMetrics::Advance(char32_t code)const{const auto i=glyphs.find(code);return i==glyphs.end()?0:i->second.advance;}
std::size_t SourceFontMetrics::CharacterAtPixel(std::u32string_view text,float pixel)const{if(pixel<=0)return 0;float advance{};for(std::size_t i=0;i<text.size();++i){advance+=Advance(text[i]);if(pixel<advance)return i;}return text.size();}
}
