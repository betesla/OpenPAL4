#include "core/saves/native_dialog_settings_snapshot.h"
#include "core/scripting/event_progress_keys.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace pal4 {
namespace {
constexpr std::uint32_t kStoryAddress = 0x70000000u;
std::uint32_t StoryAddress(const void* data) {
    if constexpr (sizeof(void*) == sizeof(std::uint32_t))
        return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(data));
    return kStoryAddress;
}
}

void NativeDialogSettingsSnapshot::Reset(DialogManagerState& state) {
    state_ = &state;
    trees_.clear();
    stories_.fill(0u);
    audio_.fill(0.0f);
    atomic_scale_ = 0.0f;
    effect_squared_ = 0.0f;
    state = {};
    const auto defaults=GlobalDataSettings::DefaultState();
    for(std::size_t i=0;i<defaults.words.size();++i)state.SetWord(i*4u,defaults.words[i]);
    state.SetByte(20u,defaults.byte_14);
    audio_={std::bit_cast<float>(0x3e99999au),std::bit_cast<float>(0x3f4ccccdu),std::bit_cast<float>(0x3f4ccccdu)};
    atomic_scale_=GlobalDataSettings::ScaleDistance(defaults.words[3]);
    effect_squared_=atomic_scale_;
    const auto first = StoryAddress(stories_.data());
    state.SetWord(184u, first);
    state.SetWord(188u, first + sizeof(stories_));
    for (const auto offset : {116u, 132u, 148u, 164u})
        ClearTree(state, offset);
}

void NativeDialogSettingsSnapshot::ClearTree(
    DialogManagerState& state, const std::size_t offset) {
    if (&state != state_) throw std::invalid_argument("PAL4 settings tree owner mismatch");
    trees_[offset].clear();
    state.SetWord(offset + 4u, static_cast<std::uint32_t>(
        0x80000000u + offset));
    state.SetWord(offset + 12u, 0u);
}

void NativeDialogSettingsSnapshot::InsertTreeValue(
    DialogManagerState& state, const std::size_t offset,
    const std::uint32_t value) {
    if (&state != state_) throw std::invalid_argument("PAL4 settings tree owner mismatch");
    if(offset==132u || offset==148u || offset==164u){InsertProgressKey(state,offset,std::bit_cast<std::int32_t>(value));return;}
    auto& values = trees_[offset];
    if(offset==116u){
        InsertEventProgressKey(values,value);
    }else values.push_back(value);
    state.SetWord(offset + 12u,
                  static_cast<std::uint32_t>(values.size()));
}
void NativeDialogSettingsSnapshot::InsertProgressKey(DialogManagerState& state,std::size_t offset,std::int32_t key){
    auto& values=trees_[offset];
    const auto at=std::lower_bound(values.begin(),values.end(),key,
        [](std::uint32_t word,std::int32_t key){return std::bit_cast<std::int32_t>(word)<key;});
    if(at==values.end() || std::bit_cast<std::int32_t>(*at)!=key)
        values.insert(at,std::bit_cast<std::uint32_t>(key));
    state.SetWord(offset+12u,static_cast<std::uint32_t>(values.size()));
}
void NativeDialogSettingsSnapshot::RecordMonsterProgress(std::int32_t key){
    if(!state_->Word(136u))throw std::logic_error("Monster progress requires initialized settings tree132");
    InsertProgressKey(*state_,132u,key);
}
bool NativeDialogSettingsSnapshot::HasMonsterProgress(std::int32_t key)const{
    return HasProgressKey(132u,key);
}
void NativeDialogSettingsSnapshot::RecordEquipmentProgress(std::int32_t key){
    if(!state_->Word(168u))throw std::logic_error("Equipment progress requires initialized settings tree164");
    InsertProgressKey(*state_,164u,key);
}
bool NativeDialogSettingsSnapshot::HasEquipmentProgress(std::int32_t key)const{return HasProgressKey(164u,key);}
void NativeDialogSettingsSnapshot::RecordEventKey(std::uint32_t key){
    if(!state_->Word(120u))throw std::logic_error("Event progress requires initialized settings tree116");
    InsertTreeValue(*state_,116u,key);
}
bool NativeDialogSettingsSnapshot::HasEventKey(std::uint32_t key)const{
    const auto found=trees_.find(116u);return found!=trees_.end() &&
        ContainsEventProgressKey(found->second,key);
}
bool NativeDialogSettingsSnapshot::HasProgressKey(std::size_t offset,std::int32_t key)const{
    const auto it=trees_.find(offset);if(it==trees_.end())return false;
    const auto& v=it->second;const auto at=std::lower_bound(v.begin(),v.end(),key,
        [](std::uint32_t word,std::int32_t key){return std::bit_cast<std::int32_t>(word)<key;});
    return at!=v.end() && std::bit_cast<std::int32_t>(*at)==key;
}

std::size_t NativeDialogSettingsSnapshot::StoryIndex(
    const std::uint32_t address) const {
    const auto first = StoryAddress(stories_.data());
    if (address < first || address >= first + sizeof(stories_) ||
        (address - first) % sizeof(std::uint32_t) != 0u)
        throw std::out_of_range("PAL4 story word address");
    return (address - first) / sizeof(std::uint32_t);
}

void NativeDialogSettingsSnapshot::WriteStoryWord(
    const std::uint32_t address, const std::uint32_t value) {
    stories_[StoryIndex(address)] = value;
}

std::uint32_t NativeDialogSettingsSnapshot::StoryWord(
    const std::uint32_t address) {
    return stories_[StoryIndex(address)];
}

void NativeDialogSettingsSnapshot::SetAudioLevel(
    const std::uint32_t index, const float value) {
    audio_.at(index) = value;
}

float NativeDialogSettingsSnapshot::AudioLevel(const std::uint32_t index) {
    return audio_.at(index);
}

std::size_t NativeDialogSettingsSnapshot::AudioStreamCount(
    GlobalDataAudioCollection) {
    return 0u;
}

std::uint32_t NativeDialogSettingsSnapshot::AudioStreamAt(
    GlobalDataAudioCollection, std::size_t) {
    throw std::logic_error("PAL4 settings snapshot has no audio streams");
}

std::uint32_t NativeDialogSettingsSnapshot::AudioStreamKind(std::uint32_t) {
    throw std::logic_error("PAL4 settings snapshot has no audio streams");
}

void NativeDialogSettingsSnapshot::SetStreamVolume(std::uint32_t, float) {
    throw std::logic_error("PAL4 settings snapshot has no audio streams");
}

void NativeDialogSettingsSnapshot::RefreshStream(std::uint32_t) {
    throw std::logic_error("PAL4 settings snapshot has no audio streams");
}

void NativeDialogSettingsSnapshot::SetAtomicPluginFloatData(
    const float value) {
    atomic_scale_ = value;
}

bool NativeDialogSettingsSnapshot::HasEffectSystem() { return true; }

std::int32_t NativeDialogSettingsSnapshot::SetEffectSystemSquaredValue(
    const float value) {
    effect_squared_ = value;
    return 1;
}

void NativeDialogSettingsSnapshot::SynchronizeStoryData(
    DialogManagerState& state) {
    if(&state!=state_)throw std::invalid_argument("PAL4 story synchronization settings owner");
    if(synchronize_story_)synchronize_story_();
}
void NativeDialogSettingsSnapshot::BindStorySynchronizer(std::function<void()> synchronize) {
    if(synchronize_story_ && synchronize)
        throw std::logic_error("PAL4 live story synchronization owner is already bound");
    synchronize_story_=std::move(synchronize);
}

std::uint32_t NativeDialogSettingsSnapshot::NodeId(
    const std::size_t offset, const std::size_t index) {
    return static_cast<std::uint32_t>(offset * 65536u + index + 1u);
}

std::uint32_t NativeDialogSettingsSnapshot::FirstNode(
    const DialogManagerState& state, const std::size_t offset) {
    const auto found = trees_.find(offset);
    return found == trees_.end() || found->second.empty()
        ? state.Word(offset + 4u) : NodeId(offset, 0u);
}

std::uint32_t NativeDialogSettingsSnapshot::NextNode(
    const std::uint32_t node, bool) {
    const auto offset = static_cast<std::size_t>(node / 65536u);
    const auto index = static_cast<std::size_t>(node % 65536u - 1u);
    const auto& values = trees_.at(offset);
    if (index >= values.size())
        throw std::out_of_range("PAL4 settings tree node");
    return index + 1u == values.size()
        ? static_cast<std::uint32_t>(0x80000000u + offset)
        : NodeId(offset, index + 1u);
}

std::uint32_t NativeDialogSettingsSnapshot::NodeValue(
    const std::uint32_t node) {
    const auto offset = static_cast<std::size_t>(node / 65536u);
    const auto index = static_cast<std::size_t>(node % 65536u - 1u);
    return trees_.at(offset).at(index);
}

}  // namespace pal4
