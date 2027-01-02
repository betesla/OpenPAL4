#pragma once
#include "ui/game/dialog_assets.h"
#include "ui/game/quantity_spinner.h"
#include "ui/game/text_window_snapshot.h"
#include <array>
#include <cstdint>
#include <stdexcept>
#include "ui/game/ui_sound_event.h"
namespace pal4::portable {
struct ControlPointerEvent {enum class Kind {move,activate,context,press};Kind kind;std::string control;float x{},y{};int row{-1};};
// Opt-in scalar-button capture, separate from existing move/activate consumers.
// A successful click delivers press, synchronous activate, then release.
struct ControlGestureEvent {
    enum class Phase {press,release,cancel};
    Phase phase;std::string control;
};
struct ControlQuantityEvent {
    enum class Phase {press,activate,release,cancel};
    Phase phase;std::string control;unsigned row{},column{};
    SpinnerDirection direction{SpinnerDirection::decrease};
};
// Availability is presentation metadata, not an authorization decision. Rich
// rows preserve their page-sized extent; ordinary cells retain individual IDs.
struct ControlListCell {std::uint32_t key{};std::string text;bool dimmed{},equipped{};std::optional<QuantitySpinnerState> quantity{};std::optional<UiImage> image{};};
struct ControlQuantityGeometry {unsigned row{},column{};std::array<float,4> decrease,value,increase;};
struct ControlListColumn {std::string title;float fraction{};std::optional<UiImage> image;};
// Centering may use a source inset before the remaining row height.
struct ControlRowImage {UiImage image;float left{},top{};bool center_vertically{};float top_inset{};};
struct ControlListRow {std::uint32_t key{};std::string text;bool dimmed{},rich{};std::vector<ControlListCell> cells{};std::optional<ControlRowImage> marker;std::optional<std::array<float,2>> text_offset;};
struct ControlListSnapshot {
    std::string title;float column_fraction{.9f},column_width{};bool header{};
    std::vector<ControlListColumn> columns;std::vector<float> column_widths;
    std::vector<ControlListRow> rows;std::vector<float> tops,heights;
    std::array<float,4> area{};float page_size{},scroll{},maximum{};
    int hover{-1},selected{-1};
    std::vector<ControlQuantityGeometry> quantities;
};
struct PageControl {
    std::optional<std::vector<std::string>> choices;
    int choice{-1};
    std::optional<bool> visible,enabled,selected,highlighted,topmost,blocks_pointer,text_wrapping;
    std::optional<std::string> text,image,sequence,bitmap_font,background_image;
    std::array<unsigned,2> bitmap_format{};
    std::optional<std::array<float,2>> size,position;
    std::optional<std::array<float,2>> image_size;
    // Normal, highlight, disabled, pushed. Values are source image URIs.
    std::optional<std::array<std::string,4>> button_images;
    std::array<std::optional<std::string>,4> button_image_overrides;
    std::optional<std::array<std::uint32_t,4>> text_colours;
    std::optional<std::array<float,4>> image_colour;
    std::optional<std::array<unsigned,2>> text_format;
    std::optional<std::array<unsigned,2>> image_format;
    std::optional<bool> clipped;
    std::optional<unsigned> variant;
    std::optional<int> role_level;
};
struct ControlPageSnapshot {bool presented{},document_open{};std::map<std::string,PageControl> controls;};
// Scalar controls, list values and source geometry. Records, costs and actions remain
// in game controllers; no legacy window or record pointer crosses this API.
class ControlPageView {
public:
    virtual ~ControlPageView()=default;
    virtual void BindInput(std::function<void(const ControlPointerEvent&)>)=0;
    // Opt-in synchronous mouse-down transport, independent of activation on
    // release. Pages whose original service advances on press use this port.
    // Source MouseButtonUp transport, independent of click/press capture.
    virtual void BindPointerRelease(std::function<void(const ControlPointerEvent&)>)=0;
    virtual void BindPointerPress(std::function<void(const ControlPointerEvent&)>)=0;
    virtual void BindOrderChanged(std::function<void()>)=0;
    virtual void OrderChanged()=0;
    virtual void BindChoiceInput(std::function<void(std::string_view,unsigned)>)=0;
    // Labels and selection only; filtering and game actions belong to controllers.
    virtual void SetChoices(std::string_view,std::span<const std::string>,unsigned selected)=0;
    // Entry first, then current option boxes in source design pixels.
    virtual std::vector<std::array<float,4>> ChoiceRectangles(std::string_view)=0;
    virtual void BindGestureInput(std::function<void(const ControlGestureEvent&)>)=0;
    // Optional modal navigation uses source scan codes and synchronous delivery.
    // The controller owns navigation/selection; the view does not interpret them.
    virtual void BindKeyInput(std::function<void(std::uint32_t)>)=0;
    virtual void Key(std::uint32_t)=0;
    // Runtime-generated source widgets (for example dynamic option rows).
    // Copies include the widget skin/content, not nested named controls.
    // New identity and parent, retaining the scalar prototype's local box
    // and type metrics even when supplied by a name-specific stylesheet.
    virtual void CopyControl(std::string_view source,std::string_view name,std::string_view parent)=0;
    virtual void ReparentControl(std::string_view name,std::string_view parent)=0;
    virtual void BindQuantityInput(std::function<void(const ControlQuantityEvent&)>)=0;
    virtual void SetQuantityRepeat(bool) {}
    virtual void SetPresented(bool)=0;
    // Hide/show without retiring the loaded RML document and decoded textures.
    // Screens reopened frequently (e.g. the System toolbar) can reuse the
    // retained document instead of re-decoding PNG imagesets on every entry.
    virtual void SetHidden(bool) {}
    virtual bool Presented()const noexcept=0;
    virtual void SetText(std::string_view,std::string_view)=0;
    virtual void SetRoleLevel(std::string_view,int) { throw std::logic_error("role level template unsupported"); }
    virtual void SetVariant(std::string_view,unsigned) {}
    virtual void SetBitmapFont(std::string_view,std::string_view,unsigned horizontal,unsigned vertical)=0;
    virtual void SetBackgroundImage(std::string_view,std::optional<UiImage>)=0;
    virtual void SetTextWrapping(std::string_view,bool)=0;
    // Horizontal: left/right/centre = 0/1/2; vertical: top/bottom/centre = 0/1/2.
    virtual void SetTextFormatting(std::string_view,unsigned horizontal,unsigned vertical)=0;
    virtual void SetClipped(std::string_view,bool)=0;
    virtual std::array<float,2> TextExtent(std::string_view)=0;
    // Formatted and plain multiline text expose the same scroll geometry.
    // Closed pages return an empty snapshot and ignore scrolling; observation
    // and keyboard scrolling must never reopen a retired document.
    virtual TextWindowSnapshot FormattedTextSnapshot(std::string_view) const=0;
    virtual void SetTextScroll(std::string_view,float position)=0;
    virtual void SetSize(std::string_view,std::array<float,2> design_pixels)=0;
    virtual void SetPosition(std::string_view,std::array<float,2> design_pixels)=0;
    virtual void SetImage(std::string_view,std::optional<UiImage>)=0;
    // Source image alignment: left/top0, right/bottom1, centre2, stretched3.
    virtual void SetImageFormatting(std::string_view,unsigned horizontal,unsigned vertical)=0;
    virtual void SetSequence(std::string_view control,std::string_view source_sequence)=0;
    virtual void SetImageColour(std::string_view,std::array<float,4>)=0;
    virtual void SetButtonImages(std::string_view,const std::array<UiImage,4>&)=0;
    // Normal, highlight, disabled, pushed; preserve the other source states.
    virtual void SetButtonImage(std::string_view,unsigned state,const UiImage&)=0;
    virtual void SetTextColour(std::string_view,std::uint32_t)=0;
    virtual void CopyNormalToHoverTextColour(std::string_view)=0;
    virtual void SetInputBlocker(std::string_view,bool)=0;
    virtual void SetAlwaysOnTop(std::string_view,bool)=0;
    virtual void SetVisible(std::string_view,bool)=0;
    virtual bool IsVisible(std::string_view,bool recursive=false)=0;
    virtual void SetEnabled(std::string_view,bool)=0;
    virtual bool IsEnabled(std::string_view)=0;
    virtual void SetSelected(std::string_view,bool)=0;
    virtual void SetHighlighted(std::string_view,bool)=0;
    virtual bool IsSelected(std::string_view)const=0;
    virtual std::array<float,4> Rectangle(std::string_view)=0;
    // Actual framebuffer-space bounds; source Rectangle remains the input API.
    virtual std::array<float,4> PhysicalRectangle(std::string_view name){return Rectangle(name);}
    virtual std::array<float,2> RelativeSize(std::string_view)=0;
    virtual std::array<float,2> RelativePosition(std::string_view)=0;
    virtual std::array<float,2> ParentSize(std::string_view)=0;
    virtual std::string HitControl(float,float)=0;
    virtual ControlPageSnapshot Snapshot()const=0;
    virtual void SetListColumn(std::string_view,std::string_view,float,bool)=0;
    virtual void SetListColumns(std::string_view,std::span<const ControlListColumn>,bool header)=0;
    virtual void SetListRows(std::string_view,std::span<const ControlListRow>,bool preserve_state=false)=0;
    virtual ControlListSnapshot ListSnapshot(std::string_view)=0;
    virtual void SetListHover(std::string_view,int,bool ensure=false)=0;
    virtual void SetListSelected(std::string_view,int)=0;
    virtual void SetListScroll(std::string_view,float)=0;
    virtual void ScrollListRow(std::string_view,unsigned,bool top)=0;
    virtual void SetFileImage(std::string_view,std::optional<std::string>)=0;
    virtual void Update(float)=0;
    virtual void Draw(float)=0;
    virtual void PointerMove(float,float)=0;
    virtual void PointerDown()=0;
    virtual void PointerUp()=0;
    virtual void PointerContext()=0;
    virtual void PointerCancel()=0;
    virtual void Scroll(float)=0;
    virtual void BindControlFeedback(std::function<void(SoundEvent)>)=0;
    virtual void SetControlFeedbackPolicy(std::string_view,ControlFeedbackPolicy)=0;
    // Appended to preserve existing control indices for other presentation backends.
    virtual void SetSystemTextFont(std::string_view, int) {}
};
}
