#pragma once
#include "ui/game/control_page_view.h"
#include "core/resources/original_database.h"
#include "ui/game/ui_object_text_display.h"
#include "ui/game/ui_object_panel_input.h"
#include "ui/game/ui_navigation_list.h"
#include <map>
#include <utility>

// Portable owner of the original CastWindow controls and Introduction records.
class RmlTitleCast final : private pal4::UiObjectTextRuntimeStub,
    private pal4::IUiObjectPanelInput, private pal4::IUiNavigationInputRuntime {
public:
    RmlTitleCast(std::shared_ptr<pal4::portable::ControlPageView>,
                 std::span<const pal4::portable::OriginalIntroduction>);
    ~RmlTitleCast();
    void Open();
    void Draw(float dt) { view_->Draw(dt); }
    void PointerMove(float x,float y) { view_->PointerMove(x,y); }
    void PointerDown() { view_->PointerDown(); }
    void PointerUp() { view_->PointerUp(); }
    void PointerCancel() { view_->PointerCancel(); }
    void Scroll(float delta) { view_->Scroll(delta); }
    void Key(unsigned);
    bool TakeClose() { return std::exchange(close_,false); }
    bool PanelVisible() const { return panel_; }
    unsigned SelectedRecordId() const { return record_; }
    pal4::portable::TextWindowSnapshot TextSnapshot() const { return view_->FormattedTextSnapshot("EditInfo"); }
private:
    static constexpr unsigned owner=0x1000, nav=owner+0x28, event=0x2000, buttons=0x3000;
    static std::string_view Name(unsigned);
    void Select(unsigned);
    void Input(const pal4::portable::ControlPointerEvent&);
    void Release(std::string_view);
    void HidePanel() override;
    float ScrollPosition() override { return TextSnapshot().scroll; }
    void SetScrollPosition(float p) override { view_->SetTextScroll("EditInfo",p); }
    void SetEnabled(unsigned,bool) override;
    void SetVisible(unsigned,bool) override;
    unsigned WindowUserId(unsigned) override;
    unsigned TriggerRecord(unsigned,unsigned) override;
    std::string_view TriggerText(unsigned) override;
    unsigned BuildCeguiString(std::string_view,unsigned) override;
    void SetText(unsigned,unsigned) override;
    void DestroyCeguiString(unsigned) override;
    int InsertActive(unsigned,unsigned) override;
    unsigned ReadWord(unsigned) override;
    void WriteWord(unsigned,unsigned) override;
    void WriteByte(unsigned,std::uint8_t) override;
    std::uint8_t ReadByte(unsigned) override;
    void RequestRedraw(unsigned) override {}
    void SetButtonSelected(unsigned,bool) override;
    bool IsDisabled(unsigned) override;
    bool IsVisible(unsigned) override;
    unsigned InvokeCycle(unsigned,unsigned,unsigned) override;
    void MouseAtCenter(unsigned) override;
    std::shared_ptr<pal4::portable::ControlPageView> view_;
    std::map<unsigned,std::string> records_;
    pal4::UiObjectState state_;
    std::string temporary_;
    unsigned code_{}, index_{},record_{};
    bool panel_{}, close_{}, captured_{};
};
