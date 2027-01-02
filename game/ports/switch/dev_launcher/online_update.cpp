#include "online_update.h"
#include "artifact_install.h"
#include <curl/curl.h>
#include <sodium.h>
#include <exception>
#include <memory>

namespace pal4::dev {
namespace {
constexpr std::string_view base_url = PAL4_P4DEV_UPDATE_BASE_URL;
constexpr std::string_view manifest_url = PAL4_P4DEV_UPDATE_MANIFEST_URL;
constexpr std::string_view artifact_url = PAL4_P4DEV_UPDATE_ARTIFACT_URL;

bool InitializeSignatureVerification() {
    static const bool initialized = [] {
#ifdef __SWITCH__
        // The devkitPro libsodium build defaults to Unix random devices.
        // Supply libnx's OS-seeded generator before its one-time initialization.
        static const randombytes_implementation switch_random{
            [] { return "libnx"; },
            [] { return static_cast<std::uint32_t>(randomGet64()); },
            nullptr, nullptr, randomGet, nullptr,
        };
        if (randombytes_set_implementation(&switch_random) != 0) return false;
#endif
        return sodium_init() >= 0;
    }();
    return initialized;
}

struct Download {
    const UpdateProgress& progress;
    std::string phase;
    std::function<void(std::span<const char>)> consume;
    std::exception_ptr failure;
    bool canceled{};

    static std::size_t Write(char* data, std::size_t size, std::size_t count, void* context) noexcept {
        auto& request = *static_cast<Download*>(context);
        try {
            request.consume({data, size * count});
            return size * count;
        } catch (...) {
            request.failure = std::current_exception();
            return 0;
        }
    }
    static int Progress(void* context, curl_off_t total, curl_off_t current, curl_off_t, curl_off_t) noexcept {
        auto& request = *static_cast<Download*>(context);
        try {
            request.canceled = !request.progress(request.phase, current < 0 ? 0 : static_cast<std::uint64_t>(current),
                                                 total < 0 ? 0 : static_cast<std::uint64_t>(total));
            return request.canceled ? 1 : 0;
        } catch (...) {
            request.failure = std::current_exception();
            return 1;
        }
    }
};

void Get(const std::string& url, Download& request, std::uint64_t max_size, long timeout) {
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(), curl_easy_cleanup);
    if (!handle) throw std::runtime_error("cannot initialize HTTPS download");
    auto* curl = handle.get();
    const auto setting = [curl](CURLoption option, auto value) {
        if (curl_easy_setopt(curl, option, value) != CURLE_OK)
            throw std::runtime_error("cannot configure HTTPS download");
    };
    setting(CURLOPT_URL, url.c_str());
    setting(CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
    setting(CURLOPT_FOLLOWLOCATION, 0L);
    setting(CURLOPT_PROXY, "");
    setting(CURLOPT_SSL_VERIFYPEER, 1L);
    setting(CURLOPT_SSL_VERIFYHOST, 2L);
    setting(CURLOPT_SSLVERSION, static_cast<long>(CURL_SSLVERSION_TLSv1_2));
    setting(CURLOPT_FAILONERROR, 1L);
    setting(CURLOPT_CONNECTTIMEOUT, 15L);
    setting(CURLOPT_TIMEOUT, timeout);
    setting(CURLOPT_LOW_SPEED_LIMIT, 1024L);
    setting(CURLOPT_LOW_SPEED_TIME, 30L);
    setting(CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(max_size));
    setting(CURLOPT_WRITEFUNCTION, &Download::Write);
    setting(CURLOPT_WRITEDATA, &request);
    setting(CURLOPT_NOPROGRESS, 0L);
    setting(CURLOPT_XFERINFOFUNCTION, &Download::Progress);
    setting(CURLOPT_XFERINFODATA, &request);
    const auto result = curl_easy_perform(curl);
    if (request.failure) std::rethrow_exception(request.failure);
    if (request.canceled) throw std::runtime_error("update canceled");
    if (result != CURLE_OK) throw std::runtime_error(curl_easy_strerror(result));
    long response{};
    if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response) != CURLE_OK || response != 200)
        throw std::runtime_error("update endpoint did not return HTTP 200");
}

std::string ReadRelease(const std::filesystem::path& receipt) {
    std::ifstream source(receipt, std::ios::binary);
    if (!source) return {};
    char bytes[257]{};
    source.read(bytes, sizeof(bytes));
    if (!source.eof() || source.bad()) return {};
    return std::string(bytes, static_cast<std::size_t>(source.gcount()));
}

void WriteRelease(const std::filesystem::path& receipt, std::string_view manifest) {
    auto staged = receipt;
    staged += ".new";
    std::ofstream output(staged, std::ios::binary | std::ios::trunc);
    output << manifest;
    output.close();
    if (!output) throw std::runtime_error("release receipt write failed");
    std::filesystem::remove(receipt);
    std::filesystem::rename(staged, receipt);
}

std::string_view VerifyManifest(std::string_view manifest) {
    if (!manifest.empty() && manifest.back() == '\n') manifest.remove_suffix(1);
    const auto newline = manifest.find('\n');
    if (newline == std::string_view::npos)
        throw std::runtime_error("update manifest does not contain a signature");
    const auto message = manifest.substr(0, newline);
    const auto signature = manifest.substr(newline + 1);
    constexpr std::string_view public_key = PAL4_P4DEV_UPDATE_PUBLIC_KEY;
    std::array<unsigned char,crypto_sign_PUBLICKEYBYTES> key_bytes{};
    std::array<unsigned char,crypto_sign_BYTES> signature_bytes{};
    const auto decode = [](auto& bytes, std::string_view hex) {
        return hex.size() == bytes.size() * 2 && hex.find_first_not_of("0123456789abcdef") == std::string_view::npos &&
            sodium_hex2bin(bytes.data(), bytes.size(), hex.data(), hex.size(), nullptr, nullptr, nullptr) == 0;
    };
    if (!decode(key_bytes, public_key) || !decode(signature_bytes, signature) ||
        crypto_sign_verify_detached(signature_bytes.data(),
            reinterpret_cast<const unsigned char*>(message.data()), message.size(), key_bytes.data()) != 0)
        throw std::runtime_error("update manifest signature is invalid");
    return message;
}

std::string ArtifactUrl(const OnlineRelease& release, const std::string& version) {
    if (!base_url.empty())
        return std::string(base_url) + "releases/" + release.artifact.sha256 + "/pal4_vulkan.nro";
    std::string url(artifact_url);
    const auto substitute = [&url](std::string_view token, std::string_view value) {
        for (std::size_t index = 0; (index = url.find(token, index)) != std::string::npos; index += value.size())
            url.replace(index, token.size(), value);
    };
    substitute("{version}", version);
    substitute("{sha256}", release.artifact.sha256);
    return url;
}
}

bool OnlineUpdateConfigured() noexcept { return !base_url.empty() || !manifest_url.empty(); }

std::string UpdateVulkan(const std::filesystem::path& target, const UpdateProgress& progress) {
    if (!OnlineUpdateConfigured()) throw std::runtime_error("update service is not configured");
    if (!progress("Preparing update verification", 0, 0)) throw std::runtime_error("update canceled");
    if (!InitializeSignatureVerification()) throw std::runtime_error("cannot initialize update signature verification");
    if (!progress("Connecting to update server", 0, 0)) throw std::runtime_error("update canceled");
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
        throw std::runtime_error("HTTPS is unavailable");
    const struct CurlCleanup { ~CurlCleanup() { curl_global_cleanup(); } } cleanup;
    std::string manifest;
    Download query{progress, "Checking for updates", [&](std::span<const char> block) {
        if (manifest.size() + block.size() > 256) throw std::runtime_error("update manifest is too large");
        manifest.append(block.data(), block.size());
    }, {}, false};
    Get(base_url.empty() ? std::string(manifest_url) : std::string(base_url) + "latest.txt", query, 256, 45);
    const auto signed_message = VerifyManifest(manifest);
    const auto release = ParseOnlineRelease(signed_message);
    const auto version = std::to_string(release.version);
    if (!progress("Checking installed game", 0, 0)) throw std::runtime_error("update canceled");
    auto receipt = target;
    receipt += ".online-release";
    const auto installed = InstalledHash(target);
    const auto previous = ReadRelease(receipt);
    if (!previous.empty()) {
        OnlineRelease local;
        try { local = ParseOnlineRelease(previous); }
        catch (const std::runtime_error&) { local = {}; }
        if (installed == local.artifact.sha256 && local.version > release.version)
            return "Installed PAL4 (" + std::to_string(local.version) + ") is newer.";
        if (installed == local.artifact.sha256 && local.version == release.version &&
            installed != release.artifact.sha256)
            throw std::runtime_error("server release is older than or conflicts with the installed release");
    }
    if (installed == release.artifact.sha256) {
        try { WriteRelease(receipt, signed_message); } catch (const std::exception&) {}
        return "PAL4 is already up to date (" + version + ").";
    }
    auto temporary = target;
    temporary += ".online-upload";
    auto backup = target;
    backup += ".previous";
    StagedArtifact artifact(release.artifact, target, temporary, backup, true);
    Download binary{progress, "Downloading " + version, [&](std::span<const char> block) {
        artifact.Append(block);
    }, {}, false};
    Get(ArtifactUrl(release, version), binary, release.artifact.bytes, 1800);
    if (!progress("Verifying and installing " + version, 0, 0)) throw std::runtime_error("update canceled");
    artifact.Commit(true);
    try { WriteRelease(receipt, signed_message); }
    catch (const std::exception&) { return "PAL4 " + version + " installed. Could not write the update receipt."; }
    return "PAL4 " + version + " installed. Select Play PAL4.";
}
}  // namespace pal4::dev
