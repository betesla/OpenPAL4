#include "ui/game/numbered_list_item.h"

#include <bit>

#include "ui/game/numbered_list_item_render.h"
#include "ui/game/numbered_row_render.h"

namespace pal4 {

namespace {
class LegacyRowPainter final : public INumberedRowPainter {
    INumberedListRenderRuntime& runtime_;
    std::uint32_t item_,cache_,font_;float modulation_;
public:
    LegacyRowPainter(INumberedListRenderRuntime& runtime,std::uint32_t item,std::uint32_t cache,std::uint32_t font,float modulation)
        :runtime_(runtime),item_(item),cache_(cache),font_(font),modulation_(modulation){}
    void Image(std::uint32_t image,const std::array<float,4>& rect,float alpha,const std::array<float,4>& clip,bool first,bool second) override {
        runtime_.CacheWhiteImage(cache_,image,rect,alpha,clip,first,second);
    }
    void Number(std::string_view,const std::array<float,4>& rect,float alpha,const std::array<float,4>& clip) override {
        const auto colour=runtime_.ModulatedBlack(item_,modulation_);
        runtime_.CacheItemText(cache_,item_+4u,font_,2u,rect,alpha,clip,colour);
    }
    void Text(std::string_view text,std::uint32_t format,const std::array<float,4>& rect,float alpha,const std::array<float,4>& clip) override {
        runtime_.CacheBlackText(cache_,text,NumberedTextEncoding::Utf8,font_,format,rect,alpha,clip);
    }
    std::uint32_t GetIconImage(std::uint32_t slot,std::uint32_t category,std::uint32_t variant) override {
        return runtime_.GetIconImage(slot,category,variant);
    }
    std::string FormatItemCount(std::uint32_t trigger,std::uint32_t count) override {return runtime_.FormatItemCount(trigger,count);}
    std::vector<NumberedGameRecord> GetGameRecords() override {return runtime_.GetGameRecords();}
    bool TriggerObject(std::uint32_t id) override {return runtime_.TriggerObject(id);}
    void TriggerPlayer(std::uint32_t id) override {runtime_.TriggerPlayer(id);}
    std::array<float,4> Intersect(const std::array<float,4>& a,const std::array<float,4>& b) override {return runtime_.IntersectRect(a,b);}
    std::string Utf8(std::string_view text) override {return runtime_.ConvertToUtf8(text);}
    std::string SceneName(const NumberedRowData&) override {
        const auto address=runtime_.ReadWord(item_+428u);
        return address?runtime_.ReadCString(address):std::string{};
    }
};
}

void NumberedListItem::Render(const std::uint32_t item,const std::uint32_t cache,
    const std::array<float,4>& rect,const float alpha,const float modulation,
    const std::array<float,4>& clip,INumberedListRenderRuntime& runtime) {
    NumberedRowData row;
    row.detail_image=runtime.ReadWord(item+504u);
    row.detail_height=runtime.ReadFloat(row.detail_image+32u);
    row.detail_width=runtime.ReadFloat(row.detail_image+28u);
    const auto font=runtime.GetSystemFont();if(!font)return;
    row.detailed=runtime.ReadWord(item+492u)!=0u;
    if(row.detailed){
        row.thumbnail=runtime.ReadWord(item+508u);
        row.alternate=runtime.ReadWord(item+444u)!=0u;
        for(unsigned slot=0;slot<4;++slot){
            row.players[slot]=runtime.ReadWord(item+448u+slot*4u);
            if(row.players[slot])row.levels[slot]=runtime.ReadWord(item+464u+slot*4u);
        }
        row.story=std::bit_cast<std::int32_t>(runtime.ReadWord(item+480u));
        row.seconds=std::bit_cast<std::int32_t>(runtime.ReadWord(item+484u));
        row.scene=runtime.ReadWord(item+488u);
    }else row.empty_image=runtime.ReadWord(item+496u);
    row.hovered=runtime.ReadByte(item+423u)!=0u;
    if(row.hovered)row.selected_image=runtime.ReadWord(item+500u);
    LegacyRowPainter painter(runtime,item,cache,font,modulation);
    RenderNumberedRow(row,rect,alpha,clip,painter);
}

std::uint32_t NumberedListItem::GetSize(
    const std::uint32_t item, const std::uint32_t output,
    INumberedListRenderRuntime& runtime) {
    runtime.WriteWord(output, runtime.ReadWord(item + 512u));
    runtime.WriteWord(output + 4u,
                      runtime.ReadWord(item + 516u));
    return output;
}

std::uint32_t NumberedListItem::SetSize(
    const std::uint32_t item, const std::uint32_t second,
    INumberedListRenderRuntime& runtime) {
    const auto image = runtime.ReadWord(item + 504u);
    runtime.WriteWord(item + 512u,
                      std::bit_cast<std::uint32_t>(
                          runtime.ReadFloat(image + 28u)));
    runtime.WriteWord(item + 516u, second);
    return image;
}

}  // namespace pal4
