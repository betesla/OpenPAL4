#pragma once

#include "ui/game/introduction_view.h"
#include <memory>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable { struct ChapterHost; }

class IntroductionPage final {
public:
    IntroductionPage(pal4::portable::ChapterHost& host, const char* log_path);
    explicit IntroductionPage(std::unique_ptr<pal4::portable::IntroductionView> view);
    ~IntroductionPage();
    IntroductionPage(const IntroductionPage&) = delete;
    IntroductionPage& operator=(const IntroductionPage&) = delete;

    void Open();
    void Close();
    void AbandonGraphics() noexcept;
    void Draw(float elapsed);
    void SetIntroductionRecords(std::span<const IntroductionRecord> records);
    void SetInformationText(std::string_view utf8);
    void PointerMove(float x, float y);
    void PointerDown();
    void PointerUp();
    void PointerCancel();
    void Scroll(float pixels);
    pal4::portable::TextWindowSnapshot TextSnapshot() const;
    void MoveSelection(int horizontal, int vertical);
    void ActivateSelection();
    bool HandleOriginalKey(std::uint32_t code);
    bool PanelVisible() const noexcept { return panel_visible_; }
    void RequestClose() noexcept;
    [[nodiscard]] std::optional<std::uint32_t> SelectedRecordId() const noexcept;
    std::optional<IntroductionPageAction> TakeAction() noexcept;

private:
    void HidePanel();
    void SelectGroup(std::size_t group);
    void SelectRecord(std::size_t slot);
    void RefreshGroup();
    void RefreshNavigationHighlight();
    std::unique_ptr<pal4::portable::IntroductionView> view_;
    std::vector<IntroductionRecord> records_;
    std::array<std::vector<std::size_t>, 4> groups_;
    std::array<std::optional<std::size_t>, 5> visible_records_;
    std::optional<std::size_t> selected_group_;
    std::optional<std::size_t> selected_record_;
    std::size_t focus_index_{};
    bool focus_sub_{};
    bool open_{};
    bool panel_visible_{};
    std::optional<IntroductionPageAction> action_;
};
