#include "launcher/core/lan/service.h"

#include <filesystem>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {
using pal4::launcher::DataLocations;
using pal4::launcher::lan::Service;
using pal4::launcher::lan::State;

struct Handle {
    std::unique_ptr<Service> service;
    std::string error;
    std::string snapshot;
};

thread_local std::string create_error;

std::string_view Text(const char *value) { return value ? std::string_view(value) : std::string_view{}; }

void JsonString(std::ostringstream &out, std::string_view value) {
    out << '"';
    constexpr char hex[] = "0123456789abcdef";
    for (const unsigned char c : value) {
        switch (c) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (c < 0x20) out << "\\u00" << hex[c >> 4] << hex[c & 15];
            else out << static_cast<char>(c);
        }
    }
    out << '"';
}

std::string Snapshot(const State &state) {
    std::ostringstream out;
    out << "{\"enabled\":" << (state.enabled ? "true" : "false")
        << ",\"shareData\":" << (state.shareData ? "true" : "false")
        << ",\"autoSync\":" << (state.autoSync ? "true" : "false")
        << ",\"busy\":" << (state.busy ? "true" : "false") << ",\"name\":";
    JsonString(out, state.name);
    out << ",\"address\":";
    JsonString(out, state.address);
    out << ",\"message\":";
    JsonString(out, state.message);
    out << ",\"pairingName\":";
    JsonString(out, state.pairingName);
    out << ",\"pairingCode\":";
    JsonString(out, state.pairingCode);
    out << ",\"done\":" << state.done << ",\"total\":" << state.total << ",\"peers\":[";
    for (std::size_t i = 0; i < state.peers.size(); ++i) {
        if (i) out << ',';
        const auto &peer = state.peers[i];
        out << "{\"id\":";
        JsonString(out, peer.id);
        out << ",\"name\":";
        JsonString(out, peer.name);
        out << ",\"address\":";
        JsonString(out, peer.address);
        out << ",\"paired\":" << (peer.paired ? "true" : "false") << '}';
    }
    out << "]}";
    return out.str();
}

template <class F> int Call(void *opaque, F &&action) noexcept {
    auto *handle = static_cast<Handle *>(opaque);
    if (!handle || !handle->service) return -1;
    try {
        std::forward<F>(action)(*handle->service);
        handle->error.clear();
        return 0;
    } catch (const std::exception &error) {
        handle->error = error.what();
    } catch (...) {
        handle->error = "unknown LAN service error";
    }
    return -1;
}
} // namespace

extern "C" {

void *pal4_lan_create(const char *root, const char *save_directory,
                      const char *state_directory, const char *name, const char *ui_directory) noexcept {
    try {
        if (Text(root).empty() || Text(save_directory).empty() || Text(state_directory).empty())
            throw std::invalid_argument("LAN paths must not be empty");
        auto handle = std::make_unique<Handle>();
        DataLocations locations;
        locations.root = std::filesystem::path(root);
        locations.standaloneUi = std::filesystem::path(Text(ui_directory));
        locations.saveDirectory = std::filesystem::path(save_directory);
        handle->service = std::make_unique<Service>(
            std::move(locations), std::filesystem::path(state_directory), std::string(Text(name)));
        create_error.clear();
        return handle.release();
    } catch (const std::exception &error) {
        create_error = error.what();
    } catch (...) {
        create_error = "unknown LAN service initialization error";
    }
    return nullptr;
}

const char *pal4_lan_create_error() noexcept { return create_error.c_str(); }

void pal4_lan_destroy(void *opaque) noexcept {
    auto *handle = static_cast<Handle *>(opaque);
    if (!handle) return;
    try {
        if (handle->service) handle->service->pause();
    } catch (...) {
    }
    delete handle;
}

const char *pal4_lan_state_json(void *opaque) noexcept {
    auto *handle = static_cast<Handle *>(opaque);
    if (!handle || !handle->service) return "{}";
    try {
        handle->snapshot = Snapshot(handle->service->state());
        handle->error.clear();
    } catch (const std::exception &error) {
        handle->error = error.what();
        handle->snapshot = "{}";
    } catch (...) {
        handle->error = "unknown LAN state error";
        handle->snapshot = "{}";
    }
    return handle->snapshot.c_str();
}

const char *pal4_lan_last_error(void *opaque) noexcept {
    const auto *handle = static_cast<const Handle *>(opaque);
    return handle ? handle->error.c_str() : "invalid LAN service handle";
}

int pal4_lan_configure(void *opaque, int enabled, int share_data, int auto_sync) noexcept {
    return Call(opaque, [&](Service &service) {
        service.configure(enabled != 0, share_data != 0, auto_sync != 0);
    });
}
int pal4_lan_discover(void *opaque, const char *ipv4) noexcept {
    return Call(opaque, [&](Service &service) { service.discover(std::string(Text(ipv4))); });
}
int pal4_lan_pair(void *opaque, const char *peer_id) noexcept {
    return Call(opaque, [&](Service &service) { service.pair(std::string(Text(peer_id))); });
}
int pal4_lan_confirm(void *opaque, int accept, const char *displayed_code) noexcept {
    return Call(opaque, [&](Service &service) { service.confirm(accept != 0, Text(displayed_code)); });
}
int pal4_lan_forget(void *opaque, const char *peer_id) noexcept {
    return Call(opaque, [&](Service &service) { service.forget(std::string(Text(peer_id))); });
}
int pal4_lan_fetch_data(void *opaque, const char *peer_id) noexcept {
    return Call(opaque, [&](Service &service) { service.fetchData(std::string(Text(peer_id))); });
}
int pal4_lan_sync(void *opaque, const char *peer_id) noexcept {
    return Call(opaque, [&](Service &service) { service.sync(std::string(Text(peer_id))); });
}
int pal4_lan_cancel(void *opaque) noexcept {
    return Call(opaque, [](Service &service) { service.cancel(); });
}
int pal4_lan_pause(void *opaque) noexcept {
    return Call(opaque, [](Service &service) { service.pause(); });
}
int pal4_lan_resume(void *opaque) noexcept {
    return Call(opaque, [](Service &service) { service.resume(); });
}

} // extern "C"
