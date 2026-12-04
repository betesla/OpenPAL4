#include "ui/game/bitmap_font.h"
#include <tinyxml.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
std::string Attribute(const TiXmlElement& e,const char* name){const auto* value=e.Attribute(name);Require(value,"bitmap XML attribute missing");return value;}
float Number(const TiXmlElement& e,const char* name,float fallback){if(!e.Attribute(name))return fallback;const auto text=Attribute(e,name);std::size_t end{};const auto value=std::stof(text,&end);Require(end==text.size(),"bitmap XML invalid numeric suffix");Require(std::isfinite(value),"bitmap XML non-finite metric");return value;}
std::string Member(std::string value){std::replace(value.begin(),value.end(),'\\','/');constexpr std::string_view prefix="gamedata/ui/";Require(value.starts_with(prefix),"bitmap resource outside UI package");value.erase(0,prefix.size());Require(!value.empty()&&value.find("..") == value.npos&&value.find(':')==value.npos,"invalid bitmap resource member");return value;}
void Xml(DialogAssets& assets,std::string_view member,TiXmlDocument& doc){const auto bytes=assets.Read(member);Require(bytes.size()<=2*1024*1024&&std::find(bytes.begin(),bytes.end(),0)==bytes.end(),"invalid bitmap XML length/NUL");doc.Parse(std::string(bytes.begin(),bytes.end()).c_str(),nullptr,TIXML_ENCODING_LEGACY);Require(!doc.Error()&&doc.RootElement(),"invalid bitmap XML");}
}
BitmapFont ReadBitmapFont(DialogAssets& assets,std::string_view member){
    Require(member.starts_with("fonts/")&&member.ends_with(".font"),"invalid bitmap font definition");TiXmlDocument xml;Xml(assets,member,xml);const auto& root=*xml.RootElement();Require(std::string_view(root.Value())=="Font","bitmap font XML root");Require(Attribute(root,"Type")=="Static","bitmap font requires Static definition");
    BitmapFont font;font.name=Attribute(root,"Name");font.definition=member;font.imageset=Member(Attribute(root,"Filename"));font.native_width=Number(root,"NativeHorzRes",640);font.native_height=Number(root,"NativeVertRes",480);Require(font.native_width>0&&font.native_height>0,"invalid bitmap native resolution");
    const std::string scale=root.Attribute("AutoScaled")?root.Attribute("AutoScaled"):"false";font.auto_scaled=scale=="true"||scale=="True";
    TiXmlDocument images;Xml(assets,font.imageset,images);const auto& set=*images.RootElement();Require(std::string_view(set.Value())=="Imageset","bitmap imageset XML root");font.imageset_name=Attribute(set,"Name");const auto image_member=Member(Attribute(set,"Imagefile"));std::map<std::string,BitmapGlyph> glyphs;
    for(auto* image=set.FirstChildElement("Image");image;image=image->NextSiblingElement("Image")){
        const auto integer=[&](const char* name){const auto value=Number(*image,name,-1);Require(value>=0&&value<=32768&&std::floor(value)==value,"invalid bitmap image rectangle");return int(value);};
        BitmapGlyph glyph;auto& sprite=glyph.image;sprite={image_member,integer("XPos"),integer("YPos"),integer("Width"),integer("Height"),0,0};Require(sprite.width>0&&sprite.height>0,"empty bitmap glyph");sprite.logical_width=float(sprite.width);sprite.logical_height=float(sprite.height);glyph.offset_x=Number(*image,"XOffset",0);glyph.offset_y=Number(*image,"YOffset",0);Require(glyphs.emplace(Attribute(*image,"Name"),glyph).second,"duplicate bitmap image");
    }
    for(auto* mapping=root.FirstChildElement("Mapping");mapping;mapping=mapping->NextSiblingElement("Mapping")){
        const auto code_text=Attribute(*mapping,"Codepoint");Require(!code_text.empty()&&code_text.find_first_not_of("0123456789")==code_text.npos,"invalid bitmap codepoint syntax");const auto code=std::stoul(code_text);Require(code<=0x10ffff&&(code<0xd800||code>0xdfff),"invalid bitmap codepoint");auto glyph=glyphs.at(Attribute(*mapping,"Image"));
        const auto advance=Number(*mapping,"HorzAdvance",-1);glyph.advance=advance<0?glyph.image.logical_width+glyph.offset_x:advance;Require(glyph.advance>=0&&glyph.advance<=32768,"invalid bitmap glyph advance");glyph.advance=std::floor(glyph.advance);
        Require(font.glyphs.emplace(char32_t(code),glyph).second,"duplicate bitmap codepoint");font.height=std::max(font.height,glyph.image.logical_height);font.baseline=std::max(font.baseline,-glyph.offset_y);
    }
    Require(!font.glyphs.empty(),"bitmap font has no glyphs");font.line_spacing=font.height;return font;
}
float BitmapFont::TextExtent(std::u32string_view text)const{float advance{},extent{};for(auto code:text)if(auto i=glyphs.find(code);i!=glyphs.end()){const auto& glyph=i->second;extent=std::max(extent,advance+glyph.image.logical_width+glyph.offset_x);advance+=glyph.advance;}return std::max(extent,advance);}
BitmapTextLayout LayoutBitmapText(const BitmapFont& font,std::u32string_view text,float width,float height,unsigned horizontal,unsigned vertical){
    Require(std::isfinite(width)&&std::isfinite(height)&&width>=0&&height>=0&&horizontal<3&&vertical<3,"invalid bitmap layout area/format");BitmapTextLayout layout;std::vector<std::u32string_view> lines;std::size_t begin{};
    do{const auto end=text.find(U'\n',begin);lines.push_back(text.substr(begin,end==text.npos?text.size()-begin:end-begin));if(end==text.npos)break;begin=end+1;}while(begin<=text.size());
    layout.lines=unsigned(lines.size());layout.height=float(layout.lines)*font.line_spacing;const auto top=vertical==1?height-layout.height:vertical==2?(height-layout.height)/2:0;
    for(unsigned line=0;line<lines.size();++line){const auto extent=font.TextExtent(lines[line]);layout.width=std::max(layout.width,extent);float x=horizontal==1?width-extent:horizontal==2?(width-extent)/2:0;
        for(auto code:lines[line])if(auto i=font.glyphs.find(code);i!=font.glyphs.end()){const auto& glyph=i->second;layout.glyphs.push_back({code,x+glyph.offset_x,top+float(line)*font.line_spacing+font.baseline+glyph.offset_y});x+=glyph.advance;}}
    return layout;
}
}
