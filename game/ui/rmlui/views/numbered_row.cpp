#include "ui/rmlui/views/numbered_row.h"
#include "ui/rmlui/views/session.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace pal4::rmlui {
namespace {
using Rect=std::array<float,4>;
std::string Box(const Rect& r){
    return "position:absolute;left:"+std::to_string(r[2])+"dp;top:"+std::to_string(r[0])+
        "dp;width:"+std::to_string(r[3]-r[2])+"dp;height:"+std::to_string(r[1]-r[0])+"dp;";
}
class Painter final : public INumberedRowPainter {
    INumberedListRenderDataRuntime& data_;
    const RowImageUri& image_;const RowTextCodec& utf8_;
    void Add(std::string content,Rect rect,float alpha,const Rect& clip){
        // The original RenderCache clips to the supplied list/icon clip, not
        // to the text formatting box. Ascenders/descenders can exceed that box.
        const auto area=clip;
        if(area[1]<=area[0] || area[3]<=area[2])return;
        const Rect local{rect[0]-area[0],rect[1]-area[0],rect[2]-area[2],rect[3]-area[2]};
        markup+="<div style=\""+Box(area)+"overflow:hidden;clip:always;pointer-events:none;opacity:"+std::to_string(alpha)+";\">";
        markup+="<div style=\""+Box(local)+"pointer-events:none;\">"+content+"</div></div>";
    }
    void TextContent(std::string_view text,std::uint32_t format,const Rect& rect,float alpha,const Rect& clip){
        if(format!=0 && format!=2)throw std::invalid_argument("unsupported original save text alignment");
        Add("<span style=\"display:block;width:100%;white-space:pre;color:#000000ff;text-align:"+
            std::string(format==2?"center":"left")+";\">"+EscapeText(text)+"</span>",rect,alpha,clip);
    }
public:
    std::string markup;
    Painter(INumberedListRenderDataRuntime& data,const RowImageUri& image,const RowTextCodec& utf8)
        :data_(data),image_(image),utf8_(utf8){}
    void Image(std::uint32_t key,const Rect& rect,float alpha,const Rect& clip,bool,bool second) override {
        if(second)throw std::invalid_argument("unsupported original save image mode");
        Add("<img src=\""+EscapeText(image_(key))+"\" style=\"position:absolute;left:0;top:0;width:100%;height:100%;pointer-events:none;\"/>",rect,alpha,clip);
    }
    void Number(std::string_view text,const Rect& rect,float alpha,const Rect& clip) override {TextContent(text,2,rect,alpha,clip);}
    void Text(std::string_view text,std::uint32_t format,const Rect& rect,float alpha,const Rect& clip) override {TextContent(text,format,rect,alpha,clip);}
    Rect Intersect(const Rect& a,const Rect& b) override {return {std::max(a[0],b[0]),std::min(a[1],b[1]),std::max(a[2],b[2]),std::min(a[3],b[3])};}
    std::string Utf8(std::string_view value) override {return utf8_(value);}
    std::uint32_t GetIconImage(std::uint32_t slot,std::uint32_t category,std::uint32_t variant) override {return data_.GetIconImage(slot,category,variant);}
    std::string FormatItemCount(std::uint32_t trigger,std::uint32_t count) override {return data_.FormatItemCount(trigger,count);}
    std::vector<NumberedGameRecord> GetGameRecords() override {return data_.GetGameRecords();}
    bool TriggerObject(std::uint32_t scene) override {return data_.TriggerObject(scene);}
    void TriggerPlayer(std::uint32_t scene) override {data_.TriggerPlayer(scene);}
};
}
std::string NumberedRowMarkup(const NumberedRowData& row,float width,float height,
    INumberedListRenderDataRuntime& data,const RowImageUri& images,const RowTextCodec& utf8){
    if(!images || !utf8 || !std::isfinite(width) || !std::isfinite(height) || width<=0 || height<=0 ||
        !std::isfinite(row.detail_width) || !std::isfinite(row.detail_height) || row.detail_width<=0 || row.detail_height<=0)
        throw std::invalid_argument("invalid save card presentation");
    Painter painter(data,images,utf8);const Rect area{0,height,0,width};
    RenderNumberedRow(row,area,1,area,painter);return std::move(painter.markup);
}
}
