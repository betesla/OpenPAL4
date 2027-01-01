#pragma once
#include "ui/game/numbered_row_render.h"
#include <functional>
#include <memory>
#include <span>

namespace pal4::portable {
enum class SlotListKind { load, save };
struct SlotListEvent {enum class Kind{close,page,row};Kind kind;int index{};};
struct SlotListSnapshot {int page{},hover{-1};unsigned rows{};float scroll{},page_size{},row_height{};std::array<float,4> area{};bool document_open{};};
class SlotListView {
public:
    virtual ~SlotListView()=default;
    virtual void BindData(INumberedListRenderDataRuntime*,std::function<std::string(std::string_view)> codec)=0;
    virtual void BindInput(std::function<void(SlotListEvent)>)=0;
    virtual void SetPresented(bool)=0;
    virtual bool Presented() const noexcept=0;
    virtual std::uint32_t ImageKey(std::string_view set,std::string_view image)=0;
    virtual std::uint32_t Thumbnail(int slot)=0;
    // Invalidates an existing resource without opening a page or creating a key.
    virtual bool InvalidateThumbnail(int slot)=0;
    virtual std::array<float,2> ImageExtent(std::uint32_t)=0;
    virtual void SetPageLabel(int,std::string_view)=0;
    virtual void SetPage(int)=0;
    virtual void SetRows(std::span<const NumberedRowData>,float height)=0;
    virtual void SetHover(int,bool ensure_visible)=0;
    virtual void SetScroll(float)=0;
    virtual SlotListSnapshot Snapshot() const=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerCancel()=0;
    virtual void Scroll(float)=0;
    // Wheel steps are positive upwards. The list itself scrolls in design pixels.
    void ScrollWheel(float steps){Scroll(-steps*Snapshot().row_height);}
};
}
