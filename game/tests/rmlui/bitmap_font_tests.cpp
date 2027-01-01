#include "ui/game/bitmap_font.h"
#include "ui/rmlui/views/bitmap_text.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void Reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("invalid bitmap input accepted");}
}
int main()try{
    std::string font=R"(<Font Name="test" Type="Static" Filename="gamedata\ui\fonts\test.imageset" AutoScaled="true" NativeHorzRes="800" NativeVertRes="600"><Mapping Codepoint="65" Image="a"/><Mapping Codepoint="66" Image="b" HorzAdvance="6.8"/></Font>)";
    std::string images=R"(<Imageset Name="test" Imagefile="gamedata\ui\fonts\atlas.png"><Image Name="a" XPos="0" YPos="0" Width="9" Height="12" XOffset="-2" YOffset="-3"/><Image Name="b" XPos="9" YPos="0" Width="5" Height="8" XOffset="4" YOffset="2"/></Imageset>)";
    DialogAssets assets([&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{const auto& text=member=="fonts/test.font"?font:images;return std::vector<std::uint8_t>(text.begin(),text.end());});
    const auto value=ReadBitmapFont(assets,"fonts/test.font");
    Check(value.height==12&&value.baseline==3&&value.line_spacing==12&&value.auto_scaled,"static vertical metrics");
    Check(value.glyphs.at(U'A').advance==7&&value.glyphs.at(U'B').advance==6,"default/explicit advance integer truncation");
    Check(value.TextExtent(U"AB")==16&&value.TextExtent(U"B?")==9&&value.TextExtent(U"?A")==7,"advance versus right ink extent or unknown glyph policy");
    const auto layout=LayoutBitmapText(value,U"A\nB\n",20,50,2,2);
    Check(layout.lines==3&&layout.height==36&&layout.width==9&&layout.glyphs.size()==2,"line breaks and trailing empty line");
    Check(layout.glyphs[0].x==4.5f&&layout.glyphs[0].y==7&&layout.glyphs[1].x==9.5f&&layout.glyphs[1].y==24,"centred glyph offset/baseline placement");
    const auto empty=LayoutBitmapText(value,U"",20,50,0,0);Check(empty.lines==1&&empty.glyphs.empty()&&empty.height==12,"empty text line policy");
    const auto bottom=LayoutBitmapText(value,U"A",20,50,1,1);Check(bottom.glyphs[0].x==11&&bottom.glyphs[0].y==38,"right bottom alignment");
    const auto markup=pal4::rmlui::BitmapTextMarkup(value,U"A?",20,50,0,0);Check(markup.find("pal4-ui:")!=markup.npos&&markup.find("left:-2.000000dp")!=markup.npos&&markup.find("pointer-events:none")!=markup.npos,"glyph markup loses original crop/offset");
    const auto hd=pal4::rmlui::BitmapTextMarkup(value,U"AB",20,50,0,0,
        [](char32_t cp){return cp==U'A'?"../skins/hd-test-65.tga":"";});
    Check(hd.find("../skins/hd-test-65.tga")!=hd.npos&&hd.find("left:-2.000000dp")!=hd.npos&&
          hd.find("width:9.000000dp")!=hd.npos&&hd.find("pal4-ui:fonts/atlas.png?9,0,5,8,0")!=hd.npos,
          "HD glyph fallback or bitmap metrics changed");
    Reject([&]{(void)LayoutBitmapText(value,U"A",-1,10,0,0);});Reject([&]{(void)LayoutBitmapText(value,U"A",10,10,3,0);});
    font.replace(font.find("Codepoint=\"65\""),14,"Codepoint=\"65x\"");Reject([&]{(void)ReadBitmapFont(assets,"fonts/test.font");});
    Reject([&]{(void)ReadBitmapFont(assets,"fonts/../test.font");});
    font=R"(<Font Name="bad" Type="Static" Filename="gamedata/ui/../outside.imageset"/>)";Reject([&]{(void)ReadBitmapFont(assets,"fonts/test.font");});
    font=R"(<Font Name="bad" Type="Static" Filename="gamedata/ui/fonts/test.imageset"><Mapping Codepoint="55296" Image="a"/></Font>)";Reject([&]{(void)ReadBitmapFont(assets,"fonts/test.font");});
    font=R"(<Font Name="bad" Type="Static" Filename="gamedata/ui/fonts/test.imageset"><Mapping Codepoint="65" Image="absent"/></Font>)";Reject([&]{(void)ReadBitmapFont(assets,"fonts/test.font");});
    font="<Font>";Reject([&]{(void)ReadBitmapFont(assets,"fonts/test.font");});
    std::cout<<"bitmap font parser, ink extent, formatting and input validation passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
