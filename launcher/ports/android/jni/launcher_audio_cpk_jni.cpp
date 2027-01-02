#include "launcher/core/import/audio_cpk.h"

#include <jni.h>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using pal4::launcher::audio_cpk::Kind;

void check(JNIEnv *env) {
    if (env->ExceptionCheck()) throw 0;
}

std::string text(JNIEnv *env, jbyteArray bytes) {
    if (!bytes) throw std::runtime_error("缺少音频资源路径");
    const auto size = env->GetArrayLength(bytes);
    check(env);
    std::string value(static_cast<std::size_t>(size), '\0');
    if (size) {
        env->GetByteArrayRegion(bytes, 0, size, reinterpret_cast<jbyte *>(value.data()));
        check(env);
    }
    return value;
}

jbyteArray bytes(JNIEnv *env, std::string_view value) {
    auto result = env->NewByteArray(static_cast<jsize>(value.size()));
    check(env);
    if (!value.empty()) {
        env->SetByteArrayRegion(result, 0, static_cast<jsize>(value.size()),
            reinterpret_cast<const jbyte *>(value.data()));
        check(env);
    }
    return result;
}

Kind kind(jint value) {
    if (value == 0) return Kind::Sound;
    if (value == 1) return Kind::Music;
    throw std::runtime_error("音频归档类型无效");
}

void ioError(JNIEnv *env, const char *message) {
    auto type = env->FindClass("java/io/IOException");
    if (type) env->ThrowNew(type, message);
}
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_pal4_port_AudioCpk_nativeExpectedDigest(JNIEnv *env, jclass, jint value) {
    try {
        return bytes(env, pal4::launcher::audio_cpk::ExpectedDigest(kind(value)));
    } catch (int) { return nullptr; }
      catch (const std::exception &e) { ioError(env, e.what()); return nullptr; }
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_pal4_port_AudioCpk_nativeBuild(JNIEnv *env, jclass, jint value, jobjectArray inputs,
                                        jbyteArray outputBytes, jobject cancellation) {
    try {
        if (!inputs || !cancellation) throw std::runtime_error("音频归档参数无效");
        const auto count = env->GetArrayLength(inputs);
        check(env);
        std::vector<fs::path> files;
        files.reserve(static_cast<std::size_t>(count));
        for (jsize i = 0; i < count; ++i) {
            auto item = static_cast<jbyteArray>(env->GetObjectArrayElement(inputs, i));
            check(env);
            const auto raw = text(env, item);
            env->DeleteLocalRef(item);
            files.emplace_back(std::u8string_view(reinterpret_cast<const char8_t *>(raw.data()), raw.size()));
        }
        const auto rawOutput = text(env, outputBytes);
        const fs::path output(std::u8string_view(reinterpret_cast<const char8_t *>(rawOutput.data()), rawOutput.size()));
        auto continueMethod = env->GetMethodID(env->GetObjectClass(cancellation), "getAsBoolean", "()Z");
        check(env);
        const auto digest = pal4::launcher::audio_cpk::Build(kind(value), files, output, [=] {
            const auto keepGoing = env->CallBooleanMethod(cancellation, continueMethod) == JNI_TRUE;
            check(env);
            return keepGoing;
        });
        return bytes(env, digest);
    } catch (int) { return nullptr; }
      catch (const std::exception &e) { ioError(env, e.what()); return nullptr; }
}
