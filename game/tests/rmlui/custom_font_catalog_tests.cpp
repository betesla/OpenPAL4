#include "../../ui/rmlui/views/custom_font_catalog.h"
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main()try{
    using pal4::rmlui::detail::ParseCustomFontCatalog;
    const auto fonts=ParseCustomFontCatalog("fonts/pal4-lishu.ttf\tpal4-lishu\r\nfonts/other.TTC\tother\n");
    Check(fonts.size()==2&&fonts[0].file=="fonts/pal4-lishu.ttf"&&fonts[0].family=="pal4-lishu","custom font mapping changed");
    Check(ParseCustomFontCatalog("").empty(),"empty optional custom font catalog rejected");
    for(const auto* row:{"C:/Windows/Fonts/font.ttf\tfamily","/fonts/font.ttf\tfamily",
        "fonts/../font.ttf\tfamily","fonts//font.ttf\tfamily","fonts/font.png\tfamily",
        "fonts/font.ttf\tfamily\textra","fonts/font.ttf\t","fonts/font.ttf\tinvalid family",
        "fonts/a.ttf\tfamily\nfonts/b.ttf\tfamily"}){
        bool rejected=false;try{(void)ParseCustomFontCatalog(row);}catch(const std::exception&){rejected=true;}
        Check(rejected,"invalid custom font catalog accepted");
    }
    std::cout<<"PASS custom font aliases, CRLF, optional catalog, installed members and duplicate rejection\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
