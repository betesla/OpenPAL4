#pragma once
#include "ui/game/control_page_view.h"
#include "core/resources/original_database.h"
#include "ui/game/mission_window_list.h"
#include <memory>

namespace pal4::portable {
struct MissionPageServices {
    std::function<MissionRecordSlots()> assigned;
    std::function<std::span<const OriginalMission>()> missions;
    std::function<std::span<const OriginalStoryDescription>()> chapters;
    std::function<std::int32_t()> story;
    std::function<std::string(unsigned)> trigger;
    std::function<void(unsigned,unsigned,unsigned)> event;
    std::function<void(unsigned)> tutorial;
};
struct MissionPageSnapshot {
    bool visible{},mission_mode{};std::vector<unsigned> activity;
    ControlListSnapshot list,story;std::string description;
};
// Owns page navigation and presentation only. Records, unlock state, tutorial
// persistence and the surrounding System state belong to the injected services.
class MissionPage final {
public:
    MissionPage(std::shared_ptr<ControlPageView>,UiReader,MissionPageServices);
    ~MissionPage();
    MissionPage(const MissionPage&)=delete;
    MissionPage& operator=(const MissionPage&)=delete;
    void SetVisible(bool);
    bool Key(unsigned source_scan_code);
    MissionPageSnapshot Snapshot();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
