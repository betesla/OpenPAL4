#pragma once
#include "ui/game/ui_i18n_generated.h"
#include <array>
#include <atomic>
#include <cstdlib>
#include <initializer_list>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace pal4::portable::i18n {

enum class Locale : int { ZhCn = 0, ZhTw = 1, EnUs = 2, JaJp = 3, ItIt = 4 };
inline constexpr int kLocaleCount = detail::kLocaleCount;

inline constexpr int LocaleIndex(Locale locale) noexcept {
    const int v = static_cast<int>(locale);
    return (v >= 0 && v < kLocaleCount) ? v : 0;
}
inline constexpr std::string_view LocaleCode(Locale locale) noexcept {
    return detail::kLocaleCodes[LocaleIndex(locale)];
}
inline constexpr std::string_view LocaleName(Locale locale) noexcept {
    return detail::kLocaleNames[LocaleIndex(locale)];
}
inline constexpr bool IsCjkLocale(Locale locale) noexcept {
    return locale == Locale::ZhCn || locale == Locale::ZhTw || locale == Locale::JaJp;
}
inline constexpr Locale NextLocale(Locale locale) noexcept {
    return static_cast<Locale>((LocaleIndex(locale) + 1) % kLocaleCount);
}
inline constexpr Locale ParseLocale(std::string_view code) noexcept {
    if (code.empty()) return Locale::ZhCn;
    auto starts = [&](std::string_view prefix) {
        if (code.size() < prefix.size()) return false;
        for (std::size_t i = 0; i < prefix.size(); ++i) {
            char a = code[i], b = prefix[i];
            if (a == '_') a = '-';
            if (b == '_') b = '-';
            if (a >= 'A' && a <= 'Z') a = char(a + 32);
            if (b >= 'A' && b <= 'Z') b = char(b + 32);
            if (a != b) return false;
        }
        return true;
    };
    if (starts("zh-tw") || starts("zh-hant") || starts("zh-hk") || starts("zh-mo")) return Locale::ZhTw;
    if (starts("en")) return Locale::EnUs;
    if (starts("ja")) return Locale::JaJp;
    if (starts("it")) return Locale::ItIt;
    return Locale::ZhCn;
}

inline std::atomic<int> &ActiveSlot() noexcept {
    static std::atomic<int> slot{[] {
        const char *env = std::getenv("PAL4_LANG");
        return env ? LocaleIndex(ParseLocale(env)) : 0;
    }()};
    return slot;
}
inline Locale ActiveLocale() noexcept {
    const int v = ActiveSlot().load(std::memory_order_relaxed);
    return (v >= 0 && v < kLocaleCount) ? static_cast<Locale>(v) : Locale::ZhCn;
}
inline void SetActiveLocale(Locale locale) noexcept {
    ActiveSlot().store(LocaleIndex(locale), std::memory_order_relaxed);
}

// Runtime overlay map for .p4mod language packs (no engine recompile needed).
struct OverlayState {
    std::mutex mutex;
    std::array<std::unordered_map<std::string, std::string>, kLocaleCount> maps;
};
inline OverlayState &Overlay() {
    static OverlayState state;
    return state;
}
inline void ClearRuntimeOverlay() {
    auto &state = Overlay();
    std::lock_guard lock(state.mutex);
    for (auto &m : state.maps) m.clear();
}
namespace json_detail {
inline void SkipWs(std::string_view s, std::size_t &i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
}
inline void AppendUtf8(std::string &out, unsigned cp) {
    if (cp <= 0x7Fu) { out.push_back(char(cp)); }
    else if (cp <= 0x7FFu) {
        out.push_back(char(0xC0u | (cp >> 6)));
        out.push_back(char(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(char(0xE0u | (cp >> 12)));
        out.push_back(char(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(char(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(char(0xF0u | (cp >> 18)));
        out.push_back(char(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(char(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(char(0x80u | (cp & 0x3Fu)));
    }
}
inline bool ParseHex4(std::string_view s, std::size_t i, unsigned &val) {
    if (i + 4 > s.size()) return false;
    val = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        const char c = s[i + k];
        val <<= 4;
        if (c >= '0' && c <= '9') val |= unsigned(c - '0');
        else if (c >= 'a' && c <= 'f') val |= unsigned(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') val |= unsigned(c - 'A' + 10);
        else return false;
    }
    return true;
}
inline bool ParseString(std::string_view s, std::size_t &i, std::string &out) {
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    out.clear();
    while (i < s.size()) {
        const char c = s[i++];
        if (c == '"') return true;
        if (c == '\\') {
            if (i >= s.size()) return false;
            const char e = s[i++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned cp = 0;
                if (!ParseHex4(s, i, cp)) return false;
                i += 4;
                if (cp >= 0xD800u && cp <= 0xDBFFu && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    unsigned low = 0;
                    if (ParseHex4(s, i + 2, low) && low >= 0xDC00u && low <= 0xDFFFu) {
                        i += 6;
                        cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                    }
                }
                if (!cp || (cp >= 0xD800u && cp <= 0xDFFFu)) return false;
                AppendUtf8(out, cp);
                break;
            }
            default: return false;
            }
        } else {
            if (static_cast<unsigned char>(c) < 0x20) return false;
            out.push_back(c);
        }
    }
    return false;
}
} // namespace json_detail

// Parses a flat UTF-8 JSON object { "key": "value", ... } into runtime overlay.
inline std::size_t LoadRuntimeOverlayJson(Locale locale, std::string_view jsonUtf8) {
    if (jsonUtf8.size() > (1u << 20)) return 0;
    if (jsonUtf8.size() >= 3 && static_cast<unsigned char>(jsonUtf8[0]) == 0xEF &&
        static_cast<unsigned char>(jsonUtf8[1]) == 0xBB && static_cast<unsigned char>(jsonUtf8[2]) == 0xBF) {
        jsonUtf8.remove_prefix(3);
    }
    std::unordered_map<std::string, std::string> parsed;
    std::size_t i = 0;
    json_detail::SkipWs(jsonUtf8, i);
    if (i >= jsonUtf8.size() || jsonUtf8[i++] != '{') return 0;
    json_detail::SkipWs(jsonUtf8, i);
    if (i < jsonUtf8.size() && jsonUtf8[i] == '}') {
        return 0;
    }
    for (;;) {
        std::string key, val;
        json_detail::SkipWs(jsonUtf8, i);
        if (!json_detail::ParseString(jsonUtf8, i, key)) return 0;
        json_detail::SkipWs(jsonUtf8, i);
        if (i >= jsonUtf8.size() || jsonUtf8[i++] != ':') return 0;
        json_detail::SkipWs(jsonUtf8, i);
        if (!json_detail::ParseString(jsonUtf8, i, val)) return 0;
        if (key.empty() || val.empty() || !parsed.emplace(std::move(key), std::move(val)).second) return 0;
        json_detail::SkipWs(jsonUtf8, i);
        if (i >= jsonUtf8.size()) return 0;
        if (jsonUtf8[i] == ',') { ++i; continue; }
        if (jsonUtf8[i] == '}') {
            ++i;
            json_detail::SkipWs(jsonUtf8, i);
            if (i != jsonUtf8.size()) return 0;
            break;
        }
        return 0;
    }
    const std::size_t count = parsed.size();
    auto &state = Overlay();
    std::lock_guard lock(state.mutex);
    auto &target = state.maps[LocaleIndex(locale)];
    for (auto &[k, v] : parsed) target.insert_or_assign(k, std::move(v));
    return count;
}

inline constexpr std::string_view LookupBuiltin(Locale locale, std::string_view key) noexcept {
    std::size_t lo = 0, hi = detail::kEntries.size();
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        const int cmp = detail::kEntries[mid].key.compare(key);
        if (cmp == 0) {
            const auto value = detail::kEntries[mid].text[LocaleIndex(locale)];
            return value.empty() ? detail::kEntries[mid].text[0] : value;
        }
        if (cmp < 0) lo = mid + 1; else hi = mid;
    }
    return {};
}

inline std::string Tr(Locale locale, std::string_view key) {
    {
        auto &state = Overlay();
        std::lock_guard lock(state.mutex);
        const auto &map = state.maps[LocaleIndex(locale)];
        if (const auto it = map.find(std::string(key)); it != map.end()) return it->second;
    }
    const auto builtin = LookupBuiltin(locale, key);
    return builtin.empty() ? std::string(key) : std::string(builtin);
}
inline std::string Tr(std::string_view key) { return Tr(ActiveLocale(), key); }

inline std::string Format(std::string_view pattern, std::initializer_list<std::string_view> args) {
    std::string out;
    out.reserve(pattern.size() + 32);
    for (std::size_t i = 0; i < pattern.size();) {
        if (pattern[i] == '{' && i + 2 < pattern.size() && pattern[i + 1] >= '0' && pattern[i + 1] <= '9' && pattern[i + 2] == '}') {
            const std::size_t idx = static_cast<std::size_t>(pattern[i + 1] - '0');
            if (idx < args.size()) {
                out.append(*(args.begin() + idx));
                i += 3;
                continue;
            }
        }
        out.push_back(pattern[i++]);
    }
    return out;
}
inline std::string Trf(Locale locale, std::string_view key, std::initializer_list<std::string_view> args) {
    return Format(Tr(locale, key), args);
}
inline std::string Trf(std::string_view key, std::initializer_list<std::string_view> args) {
    return Trf(ActiveLocale(), key, args);
}

inline constexpr std::string_view LookupZhKey(std::string_view zh) noexcept {
    std::size_t lo = 0, hi = detail::kZhToKey.size();
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        const int cmp = detail::kZhToKey[mid].zh.compare(zh);
        if (cmp == 0) return detail::kZhToKey[mid].key;
        if (cmp < 0) lo = mid + 1; else hi = mid;
    }
    return {};
}
inline std::string TrZh(Locale locale, std::string_view zh) {
    const auto key = LookupZhKey(zh);
    return key.empty() ? std::string(zh) : Tr(locale, key);
}
inline std::string TrZh(std::string_view zh) { return TrZh(ActiveLocale(), zh); }

} // namespace pal4::portable::i18n
