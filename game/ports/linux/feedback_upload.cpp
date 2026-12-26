#include "../../app/sdl/feedback_upload_internal.h"
#include <curl/curl.h>
#include <openssl/sha.h>
#include <array>
#include <cstring>
#include <fstream>
#include <memory>

namespace pal4::sdl_game {
namespace {
struct ReceiptBuffer {
    std::array<char, feedback_detail::kMaxReceipt> bytes{};
    std::size_t used{};
};

std::size_t WriteReceipt(char* data, std::size_t size, std::size_t count, void* user) noexcept {
    auto& receipt = *static_cast<ReceiptBuffer*>(user);
    if (!size || count > (receipt.bytes.size() - receipt.used) / size) return 0;
    const auto length = size * count;
    std::memcpy(receipt.bytes.data() + receipt.used, data, length);
    receipt.used += length;
    return length;
}
}

FeedbackUploadResult UploadGameFeedback(std::string_view body) {
    if (body.empty() || body.size() > feedback_detail::kMaxBody) return {false, "Report exceeds size limit"};
    static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (initialized != CURLE_OK) return {false, "Unable to initialize HTTPS"};
    ReceiptBuffer receipt;
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr, "Content-Type: application/json"), curl_slist_free_all);
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl || !headers) return {false, "Unable to initialize HTTPS"};
    const auto set = [&](CURLoption option, auto value) {
        return curl_easy_setopt(curl.get(), option, value) == CURLE_OK;
    };
    if (!set(CURLOPT_URL, "https://pal4.pal4funs.top/v1/game-feedback") ||
        !set(CURLOPT_FOLLOWLOCATION, 0L) || !set(CURLOPT_NOSIGNAL, 1L) ||
        !set(CURLOPT_SSL_VERIFYPEER, 1L) || !set(CURLOPT_SSL_VERIFYHOST, 2L) ||
        !set(CURLOPT_CONNECTTIMEOUT, 10L) || !set(CURLOPT_TIMEOUT, 60L) ||
        !set(CURLOPT_HTTPHEADER, headers.get()) || !set(CURLOPT_POST, 1L) ||
        !set(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size())) ||
        !set(CURLOPT_POSTFIELDS, body.data()) ||
        !set(CURLOPT_WRITEFUNCTION, &WriteReceipt) || !set(CURLOPT_WRITEDATA, &receipt) ||
        curl_easy_perform(curl.get()) != CURLE_OK) return {false, "HTTPS request failed"};
    long status{};
    if (curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK ||
        (status != 200 && status != 201)) return {false, "Report server HTTP " + std::to_string(status)};
    return feedback_detail::Receipt({receipt.bytes.data(), receipt.used});
}

std::string FeedbackDeviceId() {
    // Never send the machine ID. Missing/uninitialized IDs use GameFeedback's local profile.
    std::ifstream input("/etc/machine-id");
    std::string id;
    if (!std::getline(input, id) || id.size() != 32 ||
        id.find_first_not_of("0123456789abcdef") != std::string::npos ||
        id.find_first_not_of('0') == std::string::npos) return {};
    constexpr char domain[] = "PAL4-game-feedback-v1";
    const auto material = std::string(domain, sizeof(domain)) + id;
    unsigned char digest[SHA256_DIGEST_LENGTH]{};
    if (!SHA256(reinterpret_cast<const unsigned char*>(material.data()), material.size(), digest)) return {};
    return feedback_detail::FormatDeviceId(digest);
}
}
