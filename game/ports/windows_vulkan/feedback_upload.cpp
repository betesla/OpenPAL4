#include "../../app/sdl/feedback_upload_internal.h"
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <limits>
#include <memory>
namespace pal4::sdl_game {
namespace {
struct Handle { HINTERNET value{}; ~Handle() { if (value) WinHttpCloseHandle(value); } };
}
FeedbackUploadResult UploadGameFeedback(std::string_view body) {
    using namespace feedback_detail;
    if (body.empty() || body.size() > kMaxBody) return {false, "Report exceeds size limit"};
    Handle session{WinHttpOpen(L"OpenPAL4/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 10000, 10000, 20000, 20000)) return {false, "Unable to initialize HTTPS"};
    Handle connection{WinHttpConnect(session.value, L"pal4.pal4funs.top", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value) return {false, "Unable to connect to report server"};
    Handle request{WinHttpOpenRequest(connection.value, L"POST", L"/v1/game-feedback", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    if (!request.value) return {false, "Unable to create HTTPS request"};
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect)) ||
        !WinHttpSendRequest(request.value, L"Content-Type: application/json\r\nAccept: application/json\r\n", -1L,
            const_cast<char*>(body.data()), static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0) ||
        !WinHttpReceiveResponse(request.value, nullptr)) return {false, "HTTPS request failed"};
    DWORD status{}, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr) || (status != 200 && status != 201))
        return {false, "Report server HTTP " + std::to_string(status)};
    std::string receipt;
    for (;;) {
        DWORD available{};
        if (!WinHttpQueryDataAvailable(request.value, &available)) return {false, "Unable to read server receipt"};
        if (!available) break;
        if (available > kMaxReceipt - receipt.size()) return {false, "Server receipt too large"};
        auto old = receipt.size(); receipt.resize(old + available);
        DWORD read{};
        if (!WinHttpReadData(request.value, receipt.data() + old, available, &read) || !read) return {false, "Unable to read server receipt"};
        receipt.resize(old + read);
    }
    return Receipt(receipt);
}
std::string FeedbackDeviceId() {
    HKEY key{};
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", 0,
                     KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) return {};
    wchar_t guid[128]{}; DWORD type{}, bytes = sizeof(guid);
    const auto rc = RegQueryValueExW(key, L"MachineGuid", nullptr, &type, reinterpret_cast<BYTE*>(guid), &bytes);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS || type != REG_SZ || bytes < sizeof(wchar_t) * 2 || bytes > sizeof(guid) || guid[bytes / sizeof(wchar_t) - 1] != 0) return {};
    BCRYPT_ALG_HANDLE algorithm{}; BCRYPT_HASH_HANDLE hash{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return {};
    unsigned char digest[32]{};
    constexpr char domain[] = "PAL4-game-feedback-v1";
    bool ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0 &&
              BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(domain)), sizeof(domain), 0) >= 0 &&
              BCryptHashData(hash, reinterpret_cast<PUCHAR>(guid), bytes - sizeof(wchar_t), 0) >= 0 &&
              BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    SecureZeroMemory(guid, sizeof(guid));
    return ok ? feedback_detail::FormatDeviceId(digest) : std::string{};
}
}
