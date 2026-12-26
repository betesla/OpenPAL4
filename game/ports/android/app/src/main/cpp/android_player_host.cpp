#include "player_host.h"
#include "../../../../../../app/sdl/android_virtual_pad.h"
#include "../../../../../../app/sdl/render_preference_store.h"
#include "ui/rmlui/mobile_ui.h"
#include "../../../../combat_tilt_mailbox.h"
#include "../../../../android_surface_size.h"
#include "core/session/party_debug_actions.h"
#include <SDL.h>
#include <SDL_system.h>
#include <android/log.h>
#include <atomic>
#include <bit>
#include <cstdint>
#include <jni.h>
#include <exception>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
std::atomic<std::uint64_t> visibleMovieId{};
std::atomic<std::uint64_t> pendingMovieSkip{};
pal4::portable::PartyDebugQueue partyDebug;
pal4::android::CombatTiltMailbox combatTilt;
std::atomic<bool> feedbackRequested{}, returnToTitleRequested{};
std::atomic<bool> storyAutoAdvance{}, storyAutoSpeed{};
std::atomic<bool> forceVirtualPad{},customPad{};
std::atomic<Uint32> padEventType{},nextPadGeneration{1};
enum PadKey {padA=-1,padB=-2,padX=-3,padY=-4};
std::atomic<bool> backgroundSaveRequested{};
// An even nonzero generation indicates eligibility; the low bit means held.
// A delayed input from an old view can never re-arm another story segment.
std::atomic<std::uint64_t> storySpeedGate{}, nextStorySpeedToken{2};
}

namespace pal4::vulkan {
std::uint32_t AndroidPresentedFrameCount() noexcept;

namespace {
// Posted from loadLibraries on the UI thread before each new SDL session.
std::mutex renderSettingsMutex;
RenderPreferences renderSettings;
}
extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSetRenderSettings(
    JNIEnv*, jclass, jint fps, jint anisotropy, jint distance) {
    const std::lock_guard lock(renderSettingsMutex);
    renderSettings=RenderPreferences{std::uint32_t(fps),std::uint32_t(anisotropy),std::uint32_t(distance)}.Normalized();
}

RenderPreferences LoadRenderPreferences(const std::filesystem::path&) {
    const std::lock_guard lock(renderSettingsMutex);
    return renderSettings;
}
void SaveRenderPreferences(const std::filesystem::path&,RenderPreferences value) {
    value=value.Normalized();
    auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if(!env)throw std::runtime_error("Android settings: missing JNI environment");
    auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
    auto type=activity?env->GetObjectClass(activity):nullptr;
    auto save=type?env->GetMethodID(type,"saveRenderSettings","(III)Z"):nullptr;
    const bool saved=save && env->CallBooleanMethod(activity,save,
        static_cast<jint>(value.frameRateLimit),static_cast<jint>(value.anisotropy),static_cast<jint>(value.renderDistance));
    const bool failed=env->ExceptionCheck();
    if(failed)env->ExceptionClear();
    if(type)env->DeleteLocalRef(type);
    if(activity)env->DeleteLocalRef(activity);
    if(failed || !saved)throw std::runtime_error("Android settings: cannot save display options");
    const std::lock_guard lock(renderSettingsMutex);
    renderSettings=value;
}
}

extern "C" JNIEXPORT jint JNICALL Java_org_pal4_port_VulkanActivity_nativePresentedFrameCount(
    JNIEnv*, jclass) {
    return std::bit_cast<jint>(pal4::vulkan::AndroidPresentedFrameCount());
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSurfaceSize(
    JNIEnv*, jclass, jint width, jint height) {
    pal4::android::surfaceSize.Set(width,height);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSetMobileUi(
    JNIEnv*, jclass, jboolean enabled) {
    pal4::rmlui::SetMobileUiEnabled(enabled==JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeRequestBackgroundSave(
    JNIEnv*, jclass) {
    // UI thread: the game thread owns the VM and scene, including during pause.
    backgroundSaveRequested.store(true);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSetForceVirtualPad(
    JNIEnv*, jclass, jboolean enabled) {
    forceVirtualPad.store(enabled==JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeCombatTilt(
    JNIEnv*, jclass, jlong session, jint direction) {
    combatTilt.Submit(static_cast<std::uint64_t>(session), direction);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeRequestMovieSkip(
    JNIEnv*, jclass, jlong movieId) {
    if (movieId <= 0) return;
    const auto id = static_cast<std::uint64_t>(movieId);
    if (visibleMovieId.load() == id) pendingMovieSkip.store(id);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSetStorySpeedHeld(
    JNIEnv*, jclass, jlong generation, jboolean held) {
    if(generation<=0 || (generation&1))return;
    const auto token=static_cast<std::uint64_t>(generation);
    auto expected=token|(held?0u:1u);
    storySpeedGate.compare_exchange_strong(expected,token|(held?1u:0u));
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSetStoryAutoAdvance(
    JNIEnv*, jclass, jboolean enabled) {
    storyAutoAdvance.store(enabled==JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeSetStoryAutoSpeed(
    JNIEnv*, jclass, jboolean enabled) {
    storyAutoSpeed.store(enabled==JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeRequestReturnToTitle(
    JNIEnv*, jclass) {
    returnToTitleRequested.store(true);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeDebugAction(
    JNIEnv*, jclass, jint action) {
    if(action==6)feedbackRequested.store(true);
    else partyDebug.Submit(action);
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeEnableCustomPad(
    JNIEnv*, jclass, jboolean enabled) {customPad.store(enabled==JNI_TRUE);}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeVirtualAction(
    JNIEnv* env,jclass,jint generation,jstring key,jboolean down){
    SDL_Event e{};
    e.type=padEventType.load();
    if(!e.type || !key)return;
    const char* name=env->GetStringUTFChars(key,nullptr);
    if(!name)return;
    const std::string_view id(name);
    const int code=id=="a"?padA:id=="b"?padB:id=="x"?padX:id=="jump"?padY:
        id=="enter"?SDLK_RETURN:id=="esc"?SDLK_ESCAPE:SDL_GetKeyFromName(name);
    env->ReleaseStringUTFChars(key,name);
    if(!code || (!down && code>0 && code!=SDLK_SPACE))return;
    e.user.windowID=static_cast<Uint32>(generation);
    e.user.code=code;
    e.user.data1=down?&padEventType:nullptr;
    SDL_PushEvent(&e);
}

namespace pal4::sdl_game {
AndroidVirtualPad::AndroidVirtualPad(){
    if(!customPad.load())return;
    eventType_=SDL_RegisterEvents(1);
    if(eventType_==Uint32(-1))return;
    padEventType.store(eventType_);
    enabled_=true;
}

void AndroidVirtualPad::Sync(TouchControls& controls, Page page){
    if(!enabled_)return;
    controls.UseExternalButtons(true);
    const bool jump=page==Page::field && controls.JumpVisible();
    const auto hint=controls.Layout().hint;
    if(page_==page && jump_==jump && hint_==hint)return;
    hint_=hint;
    if(page_!=page){
        generation_=nextPadGeneration.fetch_add(1);
        page_=page;
        systemPage_=-1;map_=help_=false;
    }
    jump_=jump;
    auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    auto activity=env?static_cast<jobject>(SDL_AndroidGetActivity()):nullptr;
    if(!activity){enabled_=false;controls.UseExternalButtons(false);return;}
    auto type=env->GetObjectClass(activity);
    auto method=type?env->GetMethodID(type,"presentVirtualPad","(IIZI)V"):nullptr;
    if(method)env->CallVoidMethod(activity,method,jint(page),jint(generation_),jboolean(jump),jint(hint));
    if(!method || env->ExceptionCheck()){
        env->ExceptionClear();enabled_=false;controls.UseExternalButtons(false);
        __android_log_print(ANDROID_LOG_WARN,"PAL4","Virtual button layout unavailable");
    }
    if(type)env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
}

bool AndroidVirtualPad::Consume(SDL_Event& e,TouchControls& controls){
    if(!enabled_ || e.type!=eventType_)return false;
    if(e.user.windowID!=generation_ || page_==Page::hidden)return true;
    int code=e.user.code;
    const bool down=e.user.data1!=nullptr;
    if(page_==Page::field && code==SDLK_SPACE)code=padA;
    if(page_==Page::selector){
        if(code==padA)code=SDLK_RETURN;
        if(code==padB)code=SDLK_ESCAPE;
    }
    if(code<0){
        if(code>=padY && (code!=padY || jump_ || !down))
            controls.ExternalButton(static_cast<TouchButton>(-code-1),down);
        return true;
    }
    if(!down)return true;
    if(page_==Page::field){
        if(code>=SDLK_F1 && code<=SDLK_F7){systemPage_=code-SDLK_F1;return true;}
        if(code==SDLK_ESCAPE){systemPage_=0;return true;}
        if(code==SDLK_F9){help_=true;return true;}
        if(code==SDLK_m){map_=true;return true;}
        if(code==SDLK_r){
            speed_=(speed_+1)%3;
            SDL_AndroidShowToast(speed_==1?"行走":speed_==2?"跑步":"快跑",0,-1,0,0);
            return true;
        }
    }
    e={};e.type=SDL_KEYDOWN;e.key.state=SDL_PRESSED;
    e.key.keysym.sym=code;e.key.keysym.scancode=SDL_GetScancodeFromKey(code);
    return false;
}
bool StoryAutoAdvanceEnabled() noexcept {return storyAutoAdvance.load();}
bool StoryAutoSpeedEnabled() noexcept {return storyAutoSpeed.load();}
bool TakeReturnToTitleRequest() noexcept {return returnToTitleRequested.exchange(false);}
bool TakeAndroidFeedbackRequest() noexcept {return feedbackRequested.exchange(false);}
void SetAndroidFeedbackVisible(bool visible) {
    auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if(!env)return;
    auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
    if(!activity)return;
    auto type=env->GetObjectClass(activity);
    auto method=type?env->GetMethodID(type,"setFeedbackVisibleFromNative","(Z)V"):nullptr;
    if(method)env->CallVoidMethod(activity,method,visible?JNI_TRUE:JNI_FALSE);
    if(env->ExceptionCheck()){
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_WARN,"PAL4","Unable to update feedback visibility");
    }
    if(type)env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
}
pal4::portable::PartyDebugActions TakePartyDebugActions() noexcept {return partyDebug.Take();}
namespace {
class AndroidPlayerHost final : public PlayerHost {
    float hudWidth_{},hudHeight_{};
public:
    bool ConsumeBackgroundSaveRequest() override {return backgroundSaveRequested.exchange(false);}
    bool ForceVirtualPad() const override {return forceVirtualPad.load();}
    void SaveForceVirtualPad(bool enabled) override {
        auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if(!env)throw std::runtime_error("Android virtual pad: missing JNI environment");
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
        auto type=activity?env->GetObjectClass(activity):nullptr;
        auto save=type?env->GetMethodID(type,"saveForceVirtualPad","(Z)Z"):nullptr;
        const bool saved=save && env->CallBooleanMethod(activity,save,enabled?JNI_TRUE:JNI_FALSE);
        const bool failed=env->ExceptionCheck();
        if(failed)env->ExceptionClear();
        if(type)env->DeleteLocalRef(type);
        if(activity)env->DeleteLocalRef(activity);
        if(failed || !saved)throw std::runtime_error("Android virtual pad: cannot save setting");
        forceVirtualPad.store(enabled);
    }
    ~AndroidPlayerHost() override {
        combatTilt.SetActive(false);
        partyDebug.Reset();
        feedbackRequested.store(false);
        backgroundSaveRequested.store(false);
        returnToTitleRequested.store(false);
        visibleMovieId.store(0);
        pendingMovieSkip.store(0);
        storySpeedGate.store(0);
    }
    void PresentMovieSkip(std::uint64_t id) override {
        if (visibleMovieId.exchange(id) == id) return;
        pendingMovieSkip.store(0);
        auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if (!env) return;
        auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
        if (!activity) return;
        auto type = env->GetObjectClass(activity);
        auto method = type ? env->GetMethodID(type, "updateMovieSkipButtonFromNative", "(J)V") : nullptr;
        if (method) env->CallVoidMethod(activity, method, static_cast<jlong>(id));
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            __android_log_print(ANDROID_LOG_ERROR, "PAL4", "Unable to update movie skip control");
        }
        if (type) env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
    bool ConsumeMovieSkip(std::uint64_t id) override {
        return id != 0 && pendingMovieSkip.exchange(0) == id && visibleMovieId.load() == id;
    }
    void ReportSceneSampleMask(unsigned mask) override {
        auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if(!env)return;
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
        if(!activity)return;
        auto type=env->GetObjectClass(activity);
        auto method=type?env->GetMethodID(type,"reportSceneSampleMaskFromNative","(I)V"):nullptr;
        if(method)env->CallVoidMethod(activity,method,static_cast<jint>(mask));
        if(env->ExceptionCheck()){
            env->ExceptionClear();
            __android_log_print(ANDROID_LOG_WARN,"PAL4","Unable to report MSAA capabilities");
        }
        if(type)env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
    void ReserveHudCorner(float width,float height) override {
        if(width==hudWidth_ && height==hudHeight_)return;
        auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if(!env)return;
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
        if(!activity)return;
        auto type=env->GetObjectClass(activity);
        auto method=type?env->GetMethodID(type,"reserveHudCornerFromNative","(FF)V"):nullptr;
        if(method)env->CallVoidMethod(activity,method,width,height);
        if(env->ExceptionCheck()){
            env->ExceptionClear();
            __android_log_print(ANDROID_LOG_WARN,"PAL4","Unable to reserve HUD corner");
        }
        hudWidth_=width;
        hudHeight_=height;
        if(type)env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
    int PollCombatTilt(bool selecting) override {
        const auto session=combatTilt.SetActive(selecting);
        if(!session)return combatTilt.Take();
        // Only cross into the activity on eligibility changes, never per sample.
        auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if(!env)return 0;
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
        if(!activity)return 0;
        auto type=env->GetObjectClass(activity);
        auto method=type?env->GetMethodID(type,"updateCombatTiltFromNative","(J)V"):nullptr;
        if(method)env->CallVoidMethod(activity,method,static_cast<jlong>(*session));
        if(env->ExceptionCheck()){
            env->ExceptionClear();
            __android_log_print(ANDROID_LOG_WARN,"PAL4","Unable to change combat tilt sensor state");
        }
        if(type)env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
        return 0;
    }
    void PresentStorySpeed(bool available) override {
        if((storySpeedGate.load()!=0)==available)return;
        const auto token=available?nextStorySpeedToken.fetch_add(2):0;
        storySpeedGate.store(token);
        auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        if(!env)return;
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
        if(!activity)return;
        auto type=env->GetObjectClass(activity);
        auto method=type?env->GetMethodID(type,"updateStorySpeedButtonFromNative","(J)V"):nullptr;
        if(method)env->CallVoidMethod(activity,method,static_cast<jlong>(token));
        if(env->ExceptionCheck()){
            env->ExceptionClear();
            __android_log_print(ANDROID_LOG_ERROR,"PAL4","Unable to update story speed control");
        }
        if(type)env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
    bool StorySpeedHeld() const override { return (storySpeedGate.load()&1u)!=0; }
    std::filesystem::path ShaderPath(std::string_view name) const override {
        const char* internal = SDL_AndroidGetInternalStoragePath();
        if (!internal || !*internal) throw std::runtime_error("Android private storage is unavailable");
        return std::filesystem::path(internal) / "shaders" / name;
    }
    PlayerStartupDefaults Defaults() const override {
        const char* internal = SDL_AndroidGetInternalStoragePath();
        if (!internal || !*internal) throw std::runtime_error("Android private storage is unavailable");
        const std::filesystem::path root(internal);
        const char* external = SDL_AndroidGetExternalStoragePath();
        const auto game = external && *external ? std::filesystem::path(external) : root;
        return {game / "PAL4" / "gamedata", root / "logs", root / "saves", {}, 1280, 720};
    }
};
}

int RunPlayerHost(int argc, char** argv, RunPlayer run) {
    if (!run) return 1;
    try {
        AndroidPlayerHost host;
        return run(argc, argv, host);
    } catch (const std::exception& error) {
        __android_log_print(ANDROID_LOG_ERROR, "PAL4", "Vulkan startup failed: %s", error.what());
        return 1;
    }
}
}
