#pragma once
#include "ui/game/dialog_assets.h"
#include "ui/game/dialog_text.h"
#include <array>
#include <iosfwd>
#include <map>
namespace pal4::portable {
using TutorialRect=std::array<float,4>;
struct TutorialPatch {UiImage image;TutorialRect rect{};std::uint32_t color{0xffffffff};std::string control{};};
struct UiFrameSkin {std::array<UiImage,9> pieces;std::uint32_t color{0xffffffff};};
UiFrameSkin ReadUiFrameSkin(DialogAssets&,std::string_view layout,std::string_view control);
std::vector<TutorialPatch> UiFramePatches(const UiFrameSkin&,TutorialRect);
struct TutorialInline {std::uint32_t character{};UiImage image;};
struct TutorialPresentation {
    std::vector<TutorialPatch> patches;
    bool hint_sized{},format_for_sc{};
    bool vertical_scroll{true};
    std::map<std::string,UiImage> scroll_images;
    TutorialRect text_rect{},button_rect{};
    UiImage button;
    std::string font,text;
    float font_size{},line_space{};
    std::uint32_t color{};
    std::vector<TutorialInline> images;
    std::vector<DialogTextRun> text_runs;
    std::string layout;
};
TutorialPresentation PrepareTextPanelPresentation(DialogAssets&,std::string_view layout,std::string_view control);
// Original layout and imagesets are read directly from user ui.cpk by UiReader.
UiImage ResolveTutorialImage(DialogAssets&,std::string_view set,std::string_view name);
std::vector<std::uint8_t> ReadTutorialFont(DialogAssets&,std::string_view name);
float ReadTutorialFontSize(DialogAssets&,std::string_view name);
void ResizeHintPresentation(TutorialPresentation&,float measured_width,float measured_height);
TutorialPresentation PrepareHintPresentation(DialogAssets&,std::string_view source,float x=.5f,float y=.15f,std::string_view layout="hintWindow");
TutorialPresentation PrepareHintLayout(DialogAssets&,float x=.5f,float y=.15f,std::string_view layout="hintWindow");
TutorialPresentation PrepareTutorialPresentation(DialogAssets&,std::string_view source);
TutorialPresentation PrepareTutorialLayout(DialogAssets&);
std::vector<std::string> TutorialResourceMembers(const TutorialPresentation&);
void WriteTutorialPresentation(std::ostream&,const TutorialPresentation&);
}
