#include "ui/game/rich_text_layout.h"
#include "ui/game/dialog_text.h"
#include "tinyxml.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace pal4::portable {
namespace {
// Exact CP936 literals used by OIRAMLOOK static initializers 10005560/10005600,
// extended with Japanese kinsoku (line-start/line-end prohibition) characters for ja-JP.
constexpr std::u32string_view kHeadForbid=
    U"\uff0c\uff1b\u3001\uff5e\uff01\u3002\"\u201d\uff1f\uff09\u300b\u2026\uff0d\u00b7\u2019\uff1a'\u300d\u300f"
    U"\u30fc\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u308e\u3095\u3096"
    U"\u30a1\u30a3\u30a5\u30a7\u30a9\u30c3\u30e3\u30e5\u30e7\u30ee\u30f5\u30f6"
    U"\u30fb\u3005\u309d\u309e\u30fd\u30fe\u3011\u3015\u3009\u3019\u301b\u301f";
constexpr std::u32string_view kTailForbid=
    U"\u201c\"\u300a\uff08\u300c\u300e"
    U"\u3010\u3014\u3008\u3018\u301a\u301d";
bool Backtrack(const std::u32string& head,const std::u32string& tail){
    return !head.empty() && (kTailForbid.find(head[head.size()-1])!=kTailForbid.npos ||
        (!tail.empty() && kHeadForbid.find(tail[0])!=kHeadForbid.npos));
}
}
std::vector<RichTextLine> LayoutRichText(const std::u32string& text,const DialogFontMetrics& font,
    const DialogFontMetrics& bold_font,float width,bool format_for_sc,const RichImageResolver& images,
    std::optional<std::uint32_t> normal_color,const RichFontResolver& fonts){
    if(!std::isfinite(width) || width<=0)throw std::invalid_argument("invalid FormatEditbox layout width");
    std::vector<RichTextLine> lines;RichTextLine line;
    auto finish=[&]{if(line.runs.empty())line.height=font.line_spacing;lines.push_back(std::move(line));line={};};
    auto color=normal_color;std::vector<std::pair<std::u32string,std::optional<std::uint32_t>>> colors;
    std::string font_name;std::vector<std::pair<std::string,bool>> font_stack;
    auto add=[&](RichTextRun run){run.font=font_name;run.color=color;line.width+=run.width;line.height=std::max(line.height,run.height);line.runs.push_back(std::move(run));};
    bool bold=false;
    const auto metrics=[&]() -> const DialogFontMetrics& {return !font_name.empty()&&fonts?fonts(font_name):(bold?bold_font:font);};
    auto append_text=[&](std::u32string remaining){
        const auto& selected=metrics();
        while(!remaining.empty()){
            const float extent=selected.extent(remaining);
            if(line.width+extent<=width){add({remaining,bold,{},extent,selected.line_spacing});break;}
            const auto split=remaining.length()>1?selected.character_at_pixel(remaining,width-line.width):0;
            if(!split){
                if(!line.runs.empty()){finish();continue;}
                // TextGlyph::splitByWidth cannot split a single oversized glyph.
                add({remaining,bold,{},extent,selected.line_spacing});finish();break;
            }
            auto head=remaining.substr(0,split),tail=remaining.substr(split);
            const float stable_width=selected.extent(head);
            // procSplitGlyph backtracks at most two characters, preserving the
            // original measured prefix width through StableWidthText.
            if(format_for_sc)for(unsigned n=0;n<2 && Backtrack(head,tail);++n){
                tail=head.substr(head.size()-1)+tail;head=head.substr(0,head.size()-1);
            }
            add({head,bold,{},stable_width,selected.line_spacing});finish();remaining=std::move(tail);
        }
    };
    const std::u32string bold_open(U"<font name= systemBold>"),bold_compact(U"<font name=systemBold>"),font_close(U"</font>"),default_open(U"<dc0>"),default_close(U"</dc0>");
    for(std::u32string::size_type cursor=0;cursor<text.length();){
        if(normal_color && (text.find(U"<colour",cursor)==cursor || text.find(U"<dc",cursor)==cursor)){
            const auto end=text.find('>',cursor);
            if(end==text.npos)throw std::invalid_argument("unterminated FormatEditbox colour");
            auto tag=EncodeDialogUtf8(std::u32string_view(text).substr(cursor,end-cursor+1));
            const auto closing=tag.starts_with("<colour")?"</colour>":"</"+tag.substr(1);
            std::string styled=tag+"x"+closing;
            if(tag.starts_with("<colour")){
                TiXmlDocument node;node.Parse(styled.c_str(),nullptr,TIXML_ENCODING_UTF8);
                if(node.Error()||!node.RootElement())throw std::invalid_argument("invalid FormatEditbox colour");
                if(!node.RootElement()->Attribute("alpha")){node.RootElement()->SetAttribute("alpha",255);TiXmlPrinter printer;node.Accept(&printer);styled=printer.CStr();}
            }
            const auto parsed=ParseDialogText(styled,*normal_color);
            const auto name_end=text.find_first_of(U" >",cursor+1);
            colors.emplace_back(text.substr(cursor+1,name_end-cursor-1),color);
            color=parsed.runs.at(0).color;cursor=end+1;continue;
        }
        if(normal_color && (text.find(U"</colour>",cursor)==cursor || text.find(U"</dc",cursor)==cursor)){
            if(colors.empty())throw std::invalid_argument("unbalanced FormatEditbox colour");
            const auto end=text.find('>',cursor);
            if(end==text.npos || text.substr(cursor,end-cursor+1)!=U"</"+colors.back().first+U">")
                throw std::invalid_argument("mismatched FormatEditbox colour");
            color=colors.back().second;colors.pop_back();cursor=end+1;continue;
        }
        if(fonts&&text.find(U"<font",cursor)==cursor&&cursor+5<text.size()&&std::u32string_view(U" \t\r\n").find(text[cursor+5])!=std::u32string_view::npos){
            const auto end=text.find('>',cursor);if(end==text.npos)throw std::invalid_argument("unterminated FormatEditbox font");
            const auto tag=EncodeDialogUtf8(std::u32string_view(text).substr(cursor,end-cursor+1));TiXmlDocument node;node.Parse((tag+"x</font>").c_str(),nullptr,TIXML_ENCODING_UTF8);
            if(node.Error()||!node.RootElement()||!node.RootElement()->Attribute("name"))throw std::invalid_argument("invalid FormatEditbox font");
            std::string name=node.RootElement()->Attribute("name");font_stack.emplace_back(font_name,bold);
            bold=name=="systemBold";font_name=bold?"":name;if(!font_name.empty())(void)fonts(font_name);cursor=end+1;continue;
        }
        if(fonts&&text.find(font_close,cursor)==cursor&&!font_stack.empty()){font_name=font_stack.back().first;bold=font_stack.back().second;font_stack.pop_back();cursor+=font_close.length();continue;}
        if(text.find(bold_open,cursor)==cursor){bold=true;cursor+=bold_open.length();continue;}
        if(text.find(bold_compact,cursor)==cursor){bold=true;cursor+=bold_compact.length();continue;}
        if(text.find(font_close,cursor)==cursor){bold=false;cursor+=font_close.length();continue;}
        if(text.find(default_open,cursor)==cursor){cursor+=default_open.length();continue;}
        if(text.find(default_close,cursor)==cursor){cursor+=default_close.length();continue;}
        // OIRAMLOOK XmlBreakLabelProcessor::elementStart creates a
        // BreakLineGlyph (needBreakLine=true); its elementEnd is a no-op.
        // Keep the same line and style handling as an explicit LF.
        if(text.find(U"</br>",cursor)==cursor){cursor+=5;continue;}
        if(text.find(U"<br",cursor)==cursor && cursor+3<text.size() &&
           std::u32string_view(U" />\t\r\n").find(text[cursor+3])!=std::u32string_view::npos){
            const auto end=text.find('>',cursor);
            if(end==text.npos)throw std::invalid_argument("unterminated FormatEditbox break");
            auto tag=text.substr(cursor,end-cursor+1);if(tag.size()<2||tag[tag.size()-2]!='/')tag+=U"</br>";
            TiXmlDocument doc;const auto utf8=EncodeDialogUtf8(tag);doc.Parse(utf8.c_str(),nullptr,TIXML_ENCODING_UTF8);
            if(doc.Error()||!doc.RootElement()||std::string_view(doc.RootElement()->Value())!="br")
                throw std::invalid_argument("invalid FormatEditbox break");
            cursor=end+1;finish();continue;
        }
        if(text[cursor]=='\n'){++cursor;finish();continue;}
        if(text[cursor]=='\r'){++cursor;continue;}
        if(text.find(U"<image",cursor)==cursor){
            const auto end=text.find('>',cursor);
            if(end==std::u32string::npos)throw std::invalid_argument("unterminated FormatEditbox image");
            const auto tag=text.substr(cursor,end-cursor+1);TiXmlDocument doc;
            const auto utf8=EncodeDialogUtf8(tag);doc.Parse(utf8.c_str(),nullptr,TIXML_ENCODING_UTF8);
            const auto* node=doc.RootElement();
            if(doc.Error() || !node || std::string_view(node->Value())!="image" || !node->Attribute("set") || !node->Attribute("name"))
                throw std::invalid_argument("invalid FormatEditbox image");
            const auto image=images(node->Attribute("set"),node->Attribute("name"));
            if(image.height<=0)throw std::invalid_argument("zero-height FormatEditbox image");
            const auto& selected=metrics();
            const float height=image.height>selected.line_spacing?selected.line_spacing*1.5f:image.height;
            const float image_width=height*image.width/image.height;
            if(!line.runs.empty() && line.width+image_width>width)finish();
            add({{},bold,image,image_width,height});cursor=end+1;continue;
        }
        const auto start=cursor;
        do{++cursor;}while(cursor<text.length() && text[cursor]!='<' && text[cursor]!='\n' && text[cursor]!='\r');
        append_text(text.substr(start,cursor-start));
    }
    if(!colors.empty())throw std::invalid_argument("unclosed FormatEditbox colour");
    if(!line.runs.empty() || lines.empty())finish();
    return lines;
}

} // namespace pal4::portable
