#include "../../../../../../app/sdl/feedback_upload_internal.h"
#include <SDL_system.h>
#include <jni.h>
namespace pal4::sdl_game {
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
