#pragma once
#include "feedback_upload.h"
#include <cctype>
namespace pal4::sdl_game::feedback_detail {
inline std::string FormatDeviceId(unsigned char* hash) {
    hash[6] = (hash[6] & 0x0f) | 0x40;
    hash[8] = (hash[8] & 0x3f) | 0x80;
    constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(36);
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out.push_back('-');
        out.push_back(digits[hash[i] >> 4]); out.push_back(digits[hash[i] & 15]);
    }
    return out;
}
constexpr std::size_t kMaxBody = 8 * 1024 * 1024;
constexpr std::size_t kMaxReceipt = 4096;
// IDs are opaque but restricted to a conservative printable token to avoid accepting malformed receipts.
inline FeedbackUploadResult Receipt(std::string_view json) {
    auto key = json.find("\"reportId\"");
    if (key == json.npos || json.find("\"reportId\"", key + 10) != json.npos) return {false, "Invalid server receipt"};
    auto colon = json.find(':', key + 10);
    if (colon == json.npos) return {false, "Invalid server receipt"};
    auto p = json.find_first_not_of(" \t\r\n", colon + 1);
    if (p == json.npos || json[p++] != '"') return {false, "Invalid server receipt"};
    auto end = json.find('"', p);
    if (end == json.npos || end == p || end - p > 128) return {false, "Invalid server receipt"};
    for (auto c : json.substr(p, end-p)) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) return {false, "Invalid server receipt"};
    return {true, std::string(json.substr(p, end-p))};
}
}
