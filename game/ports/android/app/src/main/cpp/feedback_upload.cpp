#include "../../../../../../app/sdl/feedback_upload_internal.h"
#include <SDL_system.h>
#include <jni.h>
#include <mutex>
#include <optional>
#include <utility>
namespace pal4::sdl_game {
// The Android UI thread must never touch RmlUi. Invalidate late callbacks
// when leaving a draft or starting a different editor.
namespace {
std::mutex editorMutex;
jlong editorToken{};
int editorField{};
std::optional<std::pair<int,std::string>> editedText;
}

extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_VulkanActivity_nativeFeedbackTextResult(
    JNIEnv* env, jclass, jlong token, jbyteArray bytes) {
    std::lock_guard lock(editorMutex);
    if (token != editorToken || !editorField) return;
    const int field = std::exchange(editorField, 0);
    if (!bytes) return; // Cancel is different from confirming a blank nickname.
    const auto length = env->GetArrayLength(bytes);
    std::string text(length, '\0');
    if (length) env->GetByteArrayRegion(bytes, 0, length, reinterpret_cast<jbyte*>(text.data()));
    if (!env->ExceptionCheck()) editedText.emplace(field, std::move(text));
}

std::optional<std::pair<int,std::string>> TakeAndroidFeedbackText() {
    std::lock_guard lock(editorMutex);
    return std::exchange(editedText, std::nullopt);
}

void ResetAndroidFeedbackText() {
    std::lock_guard lock(editorMutex);
    editorField = 0;
    editedText.reset();
}

bool EditAndroidFeedbackText(int field, const std::string& initial) {
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env || env->PushLocalFrame(4) < 0) return false;
    jlong token;
    {
        std::lock_guard lock(editorMutex);
        token = ++editorToken;
        editorField = field;
        editedText.reset();
    }
    auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
    auto type = activity ? env->GetObjectClass(activity) : nullptr;
    auto method = type ? env->GetMethodID(type, "editFeedbackTextFromNative", "(JI[B)V") : nullptr;
    auto bytes = method ? env->NewByteArray(static_cast<jsize>(initial.size())) : nullptr;
    if (bytes && !initial.empty())
        env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(initial.size()), reinterpret_cast<const jbyte*>(initial.data()));
    if (bytes && !env->ExceptionCheck()) env->CallVoidMethod(activity, method, token, field, bytes);
    const bool ok = bytes && !env->ExceptionCheck();
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    if (!ok) ResetAndroidFeedbackText();
    return ok;
}

FeedbackUploadResult UploadGameFeedback(std::string_view body) {
    using namespace feedback_detail;
    if (body.empty() || body.size() > kMaxBody) return {false, "Report exceeds size limit"};
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env) return {false, "Android JNI unavailable"};
    auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!activity) return {false, "Android activity unavailable"};
    auto type = env->GetObjectClass(activity);
    auto method = type ? env->GetMethodID(type, "uploadGameFeedbackFromNative", "([B)Ljava/lang/String;") : nullptr;
    auto bytes = method ? env->NewByteArray(static_cast<jsize>(body.size())) : nullptr;
    if (bytes) env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(body.size()), reinterpret_cast<const jbyte*>(body.data()));
    auto result = bytes && !env->ExceptionCheck() ? static_cast<jstring>(env->CallObjectMethod(activity, method, bytes)) : nullptr;
    FeedbackUploadResult out{false, "Android HTTPS request failed"};
    if (!env->ExceptionCheck() && result) {
        const char* text = env->GetStringUTFChars(result, nullptr);
        if (text) {
            std::string value(text);
            if (value.size() >= 2 && value[1] == ':') out = {value[0] == 'O', value.substr(2)};
            env->ReleaseStringUTFChars(result, text);
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (result) env->DeleteLocalRef(result);
    if (bytes) env->DeleteLocalRef(bytes);
    if (type) env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return out;
}
std::string FeedbackDeviceId() {
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env) return {};
    auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!activity) return {};
    auto type = env->GetObjectClass(activity);
    auto method = type ? env->GetMethodID(type, "feedbackDeviceIdFromNative", "()Ljava/lang/String;") : nullptr;
    auto value = method ? static_cast<jstring>(env->CallObjectMethod(activity, method)) : nullptr;
    std::string result;
    if (!env->ExceptionCheck() && value) {
        const char* text = env->GetStringUTFChars(value, nullptr);
        if (text) { result = text; env->ReleaseStringUTFChars(value, text); }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (value) env->DeleteLocalRef(value);
    if (type) env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return result;
}
}
