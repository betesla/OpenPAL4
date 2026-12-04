#include "core/session/story_synchronizer.h"
#include "core/effects/dialog_manager_data.h"
#include "core/saves/native_dialog_settings_snapshot.h"
#include <bit>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
class StoryRuntime final:public IDialogManagerStoryMergeRuntime {
public:
    StoryRuntime(NativeDialogSettingsSnapshot& settings,std::span<const std::int32_t> globals)
        :settings_(settings),globals_(globals){
        if(!globals.empty() && globals.size()!=48u)throw std::invalid_argument("chapter Story requires 48 script globals");
    }
    std::uint32_t GameInstance() override{return 0x1000u;}
    std::uint32_t GameStoryBegin(std::uint32_t collection) override{
        if(collection!=0x1154u)throw std::invalid_argument("foreign Story collection");
        return globals_.empty()?0u:0x2000u;
    }
    std::uint32_t GameStoryEnd(std::uint32_t collection) override{
        const auto begin=GameStoryBegin(collection);return begin?begin+38u*4u:0u;
    }
    std::uint32_t GameStoryObject(std::uint32_t slot) override{
        if(slot<0x2000u || slot>=0x2000u+38u*4u || (slot-0x2000u)%4u)
            throw std::out_of_range("foreign Story slot");
        return (slot-0x2000u)/4u+1u;
    }
    std::int32_t ObjectStat(std::uint32_t object) override{
        if(!object || object>38u)throw std::out_of_range("foreign Story object");
        return globals_[object==1u?0u:object+9u];
    }
    std::int32_t StoryStat(std::uint32_t address) override{return std::bit_cast<std::int32_t>(settings_.StoryWord(address));}
    void SetStoryStat(std::uint32_t address,std::int32_t value) override{settings_.WriteStoryWord(address,std::bit_cast<std::uint32_t>(value));}
private:
    NativeDialogSettingsSnapshot& settings_;
    std::span<const std::int32_t> globals_;
};
}
ChapterStorySynchronizer::ChapterStorySynchronizer(NativeDialogSettingsSnapshot& settings,Globals globals)
    :settings_(settings),globals_(std::move(globals)){
    if(!globals_)throw std::invalid_argument("chapter Story globals provider missing");
    settings_.BindStorySynchronizer([this]{Synchronize();});
}
ChapterStorySynchronizer::~ChapterStorySynchronizer(){settings_.BindStorySynchronizer({});}
void ChapterStorySynchronizer::Synchronize(){
    StoryRuntime runtime(settings_,globals_());
    (void)DialogManagerData::MergeStoryMax(settings_.State(),runtime);
}
}
