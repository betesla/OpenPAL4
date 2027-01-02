#include "launcher/core/lan/service.h"
#include <jni.h>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace {
using pal4::launcher::lan::Service;
std::string text(JNIEnv *e, jbyteArray a) {
    if (!a)
        return {};
    std::string s(static_cast<std::size_t>(e->GetArrayLength(a)), '\0');
    if (!s.empty())
        e->GetByteArrayRegion(a, 0, static_cast<jsize>(s.size()), reinterpret_cast<jbyte *>(s.data()));
    return s;
}
std::filesystem::path path(const std::string &s) { return std::filesystem::u8path(s); }
jbyteArray bytes(JNIEnv *e, const std::string &s) {
    auto a = e->NewByteArray(static_cast<jsize>(s.size()));
    if (a && !s.empty())
        e->SetByteArrayRegion(a, 0, static_cast<jsize>(s.size()), reinterpret_cast<const jbyte *>(s.data()));
    return a;
}
Service &service(jlong h) {
    if (!h)
        throw std::logic_error("LAN service is closed");
    return *reinterpret_cast<Service *>(static_cast<std::uintptr_t>(h));
}
void error(JNIEnv *e, const std::exception &x) {
    if (!e->ExceptionCheck())
        e->ThrowNew(e->FindClass("java/lang/IllegalStateException"), x.what());
}
std::string quote(const std::string &s) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 32) {
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 15];
        } else
            out += static_cast<char>(c);
    }
    return out + '"';
}
} // namespace
extern "C" JNIEXPORT jlong JNICALL Java_org_pal4_port_LauncherLan_create(JNIEnv *e, jclass, jbyteArray root,
                                                                         jbyteArray priv, jbyteArray name) {
    try {
        const auto r = path(text(e, root));
        auto *p = new Service({r, r / "save"}, path(text(e, priv)), text(e, name));
        return static_cast<jlong>(reinterpret_cast<std::uintptr_t>(p));
    } catch (const std::exception &x) {
        error(e, x);
        return 0;
    }
}
extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_LauncherLan_destroy(JNIEnv *, jclass, jlong h) {
    delete reinterpret_cast<Service *>(static_cast<std::uintptr_t>(h));
}
extern "C" JNIEXPORT jbyteArray JNICALL Java_org_pal4_port_LauncherLan_snapshot(JNIEnv *e, jclass, jlong h) {
    try {
        const auto s = service(h).state();
        std::string out = "{\"enabled\":" + std::to_string(s.enabled) +
                          ",\"share\":" + std::to_string(s.shareData) +
                          ",\"auto\":" + std::to_string(s.autoSync) + ",\"busy\":" + std::to_string(s.busy) +
                          ",\"name\":" + quote(s.name) + ",\"address\":" + quote(s.address) +
                          ",\"message\":" + quote(s.message) + ",\"pairName\":" + quote(s.pairingName) +
                          ",\"pairCode\":" + quote(s.pairingCode) + ",\"done\":" + std::to_string(s.done) +
                          ",\"total\":" + std::to_string(s.total) + ",\"peers\":[";
        for (std::size_t i = 0; i < s.peers.size(); ++i) {
            const auto &p = s.peers[i];
            if (i)
                out += ',';
            out += "{\"id\":" + quote(p.id) + ",\"name\":" + quote(p.name) +
                   ",\"address\":" + quote(p.address) + ",\"paired\":" + std::to_string(p.paired) + "}";
        }
        return bytes(e, out + "]}");
    } catch (const std::exception &x) {
        error(e, x);
        return nullptr;
    }
}
extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_LauncherLan_configure(JNIEnv *e, jclass, jlong h,
                                                                           jboolean on, jboolean share,
                                                                           jboolean sync) {
    try {
        service(h).configure(on, share, sync);
    } catch (const std::exception &x) {
        error(e, x);
    }
}
extern "C" JNIEXPORT void JNICALL Java_org_pal4_port_LauncherLan_command(JNIEnv *e, jclass, jlong h, jint op,
                                                                         jbyteArray arg) {
    try {
        auto &s = service(h);
        const auto v = text(e, arg);
        switch (op) {
        case 0:
            s.discover(v);
            break;
        case 1:
            s.pair(v);
            break;
        case 2:
            s.confirm(true, v);
            break;
        case 3:
            s.confirm(false, v);
            break;
        case 4:
            s.forget(v);
            break;
        case 5:
            s.fetchData(v);
            break;
        case 6:
            s.sync(v);
            break;
        case 7:
            s.cancel();
            break;
        case 8:
            s.pause();
            break;
        case 9:
            s.resume();
            break;
        default:
            throw std::invalid_argument("invalid LAN action");
        }
    } catch (const std::exception &x) {
        error(e, x);
    }
}
