#include "ui/game/native_ui_text_image_activities.h"
#include "ui/game/ui_text_image_animation.h"
#include "core/characters/pal_actor_control_damage_feedback.h"
#include "ui/game/jigsaw_window_result.h"
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4 {
namespace {
constexpr std::uint32_t kDamageVtable=0x842698u;
class DamageUpdate final : public IActorControlDamageFeedbackAnimationRuntime {
public:
    DamageUpdate(std::uint32_t a,IUiTextImageOverlayRuntime& r,DamageFeedbackRecord& record)
        :address_(a),runtime_(r),record_(record) {}
    void UpdateAnimationProgress(float elapsed) override {
        (void)UiTextImageAnimation::AdvanceMotion(address_,elapsed,runtime_);
        // TickAnimation must see the fields just changed by its base call.
        // Copying only before Tick would overwrite new Y/alpha/progress values.
        for(std::uint32_t i=0;i<record_.words.size();++i)
            record_.words[i]=runtime_.ReadWord(address_+i*4u);
    }
private:
    std::uint32_t address_;
    IUiTextImageOverlayRuntime& runtime_;
    DamageFeedbackRecord& record_;
};
class ResultUpdate final : public IJigsawResultOverlayRuntime {
public:
    ResultUpdate(std::uint32_t a,IUiTextImageOverlayRuntime& r):address(a),runtime(r){}
    std::uint32_t UpdateAnimationProgress(float delta) override{return UiTextImageAnimation::Advance(address,delta,runtime);}
    float ReadFloat(std::uint32_t a) override{return std::bit_cast<float>(runtime.ReadWord(a));}
    void WriteFloat(std::uint32_t a,float v) override{runtime.WriteWord(a,std::bit_cast<std::uint32_t>(v));}
    std::uint16_t CompareStatusWord(double value) override{return std::isnan(value)?0x4500u:value<1.0?0x0100u:value==1.0?0x4000u:0u;}
private:
    std::uint32_t address;IUiTextImageOverlayRuntime& runtime;
};
class Delete final : public IActorControlDamageFeedbackDeleteRuntime {
public:
    Delete(IUiTextImageOverlayRuntime& r,std::function<void(std::uint32_t)>& free)
        :runtime_(r),free_(free) {}
    void Cleanup(std::uint32_t a) override { (void)UiTextImageOverlay::Destroy(a,runtime_); }
    void Free(std::uint32_t a) override { free_(a); }
private:
    IUiTextImageOverlayRuntime& runtime_;
    std::function<void(std::uint32_t)>& free_;
};
}
NativeUiTextImageActivities::NativeUiTextImageActivities(
    IUiTextImageOverlayRuntime& r,std::function<void(std::uint32_t)> free)
    :overlay_(r),free_object_(std::move(free)) {
    if(!free_object_)throw std::invalid_argument("PAL4 UI animation object deallocator is required");
}
void NativeUiTextImageActivities::Validate(std::uint32_t a) const {
    if(!a)throw std::invalid_argument("PAL4 null UI animation");
    switch(overlay_.ReadWord(a)) {
    case UiTextImageAnimation::kVtable:
    case UiTextImageAnimation::kDelayedVtable:
    case UiTextImageAnimation::kMotionVtable:
    case UiTextImageAnimation::kPulseVtable:
    case kDamageVtable:
    case JigsawWindowResult::kOverlayVtable:return;
    default:throw std::logic_error("PAL4 unknown UI animation vtable");
    }
}
void NativeUiTextImageActivities::DeleteAnimation(std::uint32_t a) {
    Validate(a);Delete runtime(overlay_,free_object_);
    (void)PalActorControlDamageFeedback::Delete(a,1u,runtime);
}
void NativeUiTextImageActivities::AdvanceAnimation(std::uint32_t a,float elapsed) {
    Validate(a);
    if(!std::isfinite(elapsed)||elapsed<0.0f)
        throw std::invalid_argument("PAL4 UI animation elapsed must be finite and nonnegative");
    switch(overlay_.ReadWord(a)) {
    case UiTextImageAnimation::kVtable:(void)UiTextImageAnimation::Advance(a,elapsed,overlay_);break;
    case UiTextImageAnimation::kDelayedVtable:(void)UiTextImageAnimation::AdvanceDelayed(a,elapsed,overlay_);break;
    case UiTextImageAnimation::kMotionVtable:(void)UiTextImageAnimation::AdvanceMotion(a,elapsed,overlay_);break;
    case UiTextImageAnimation::kPulseVtable:(void)UiTextImageAnimation::AdvancePulse(a,elapsed,overlay_);break;
    case JigsawWindowResult::kOverlayVtable:{ResultUpdate runtime(a,overlay_);(void)JigsawResultOverlay::UpdateAnimation(a,elapsed,runtime);break;}
    case kDamageVtable:{
        DamageFeedbackRecord record;
        DamageUpdate runtime(a,overlay_,record);
        (void)PalActorControlDamageFeedback::TickAnimation(record,elapsed,runtime);
        for(std::uint32_t i=0;i<record.words.size();++i)overlay_.WriteWord(a+i*4u,record.words[i]);
        break;
    }
    }
}
void NativeUiTextImageActivities::CallAnimationEvent(std::uint32_t a,std::uint32_t) {
    Validate(a);UiTextImageOverlay::Render(a,overlay_);
}
std::uint32_t NativeUiTextImageActivities::AnimationFinished(std::uint32_t a) {
    Validate(a);return UiTextImageAnimation::IsFinished(a,overlay_);
}
}
