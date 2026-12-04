#include "ui/game/dialog_layout.h"
#include <cmath>
#include <stdexcept>
#include <limits>
#include <utility>

namespace pal4::portable {
std::vector<DialogLayoutPart> LayoutDialogNodes(const DialogFontMetrics& font,std::u32string_view text,
    std::span<const pal4::portable::DialogTextNode> nodes,float wrap_width,bool scenario_breaks){
    if(!std::isfinite(wrap_width) || wrap_width<0)throw std::invalid_argument("invalid dialogue layout width");
    if(!font.extent || !font.character_at_pixel)throw std::invalid_argument("missing dialogue font metrics");
    std::vector<DialogLayoutPart> parts;float x=0;unsigned line=0;
    std::size_t previous=0;
    const auto append=[&](std::size_t begin,std::size_t end){
        auto start=begin;
        for(;;){
            auto stop=text.find_first_of('\n',start);if(stop==std::u32string_view::npos || stop>end)stop=end;
            const auto colon=scenario_breaks?text.find_first_of(char32_t(0xff1a),start):std::u32string_view::npos;
            const bool auto_break=colon!=std::u32string_view::npos && colon<end && colon<stop;
            if(auto_break)stop=colon+1;
            if(start==stop)parts.push_back({start,start,x,line}); // 原控件保留行首/行末空 TextGlyph。
            while(start<stop){
                auto value=text.substr(start,stop-start);const float width=font.extent(value);
                auto split=value.length();bool wrapped=false;
                if(wrap_width>0 && width>wrap_width-x){
                    split=font.character_at_pixel(value,wrap_width-x);
                    if(!split && x>0){x=0;++line;continue;}
                    if(!split)split=value.length(); // 首字放不下，保留节点并裁剪。
                    wrapped=split<value.length();
                }
                parts.push_back({start,start+split,x,line});
                x+=font.extent(value.substr(0,split));start+=split;
                if(wrapped){x=0;++line;}
            }
            if(start==end && !auto_break)break;
            // OIRAMLOOK1000A450 retains the fullwidth colon and inserts a
            // zero-character BreakLineGlyph. Explicit newlines consume a char.
            parts.push_back({start,start+(auto_break?0:1),x,line,true});
            if(!auto_break)++start;
            x=0;++line;
        }
    };
    for(const auto& node:nodes){
        if(node.begin!=previous || node.end<=node.begin || node.end>text.length())throw std::invalid_argument("invalid dialogue layout nodes");
        previous=node.end;append(node.begin,node.end);
    }
    if(nodes.empty())append(0,text.length());
    else if(previous!=text.length())throw std::invalid_argument("incomplete dialogue layout nodes");
    return parts;
}
pal4::portable::DialogPageLayout MakeDialogPage(std::span<const DialogLayoutPart> parts,std::uint32_t end){
    pal4::portable::DialogPageLayout result{end,{}};result.nodes.reserve(parts.size());
    for(const auto& part:parts){
        if(part.begin>std::numeric_limits<std::uint32_t>::max() || part.end>std::numeric_limits<std::uint32_t>::max())throw std::invalid_argument("dialogue layout range exceeds limit");
        result.nodes.push_back({static_cast<std::uint32_t>(part.begin),static_cast<std::uint32_t>(part.end),part.line,part.line_break});
    }
    // 共用校验，拒绝非连续范围和无效行号。
    pal4::portable::DialogTypewriter validator;validator.Configure(result.nodes,0,end);return result;
}
std::vector<pal4::portable::DialogPageLayout> PaginateDialogNodes(float line_spacing,
    std::span<const DialogLayoutPart> parts,std::uint32_t end,float height){
    const auto whole=MakeDialogPage(parts,end);
    // 原 getTextHeight(1) 按每行 TextGlyph 高度加 1 计算分页，与绘制额外行距分开。
    const float line_height=line_spacing+1;
    if(!std::isfinite(height) || !std::isfinite(line_height) || line_height<=0 || height<line_height)
        throw std::invalid_argument("dialogue page cannot fit one text line");
    std::vector<pal4::portable::DialogPageLayout> pages;pal4::portable::DialogPageLayout page;
    float used=0;unsigned first_line=0,previous_line=std::numeric_limits<unsigned>::max();
    for(const auto& node:whole.nodes){
        if(node.line!=previous_line){
            if(!page.nodes.empty() && used+line_height>height){
                page.end=node.begin;pages.push_back(std::move(page));page={};used=0;first_line=node.line;
            }
            used+=line_height;previous_line=node.line;
        }
        page.nodes.push_back({node.begin,node.end,node.line-first_line,node.line_break});
    }
    page.end=end;pages.push_back(std::move(page));return pages;
}

} // namespace pal4::portable
