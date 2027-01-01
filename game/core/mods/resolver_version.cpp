#include "mods.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>

namespace pal4::mods {
namespace {

using Version = std::array<std::uint32_t, 3>;

bool parse(std::string_view text, Version& result) {
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto dot = text.find('.');
        if ((dot == text.npos) != (i == 2)) return false;
        const auto part = text.substr(0, dot);
        if (part.empty() || (part.size() > 1 && part.front() == '0')) return false;
        const auto end = part.data() + part.size();
        const auto parsed = std::from_chars(part.data(), end, result[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
        if (dot != text.npos) text.remove_prefix(dot + 1);
    }
    return true;
}

bool accepts(const Version* supplied, std::string_view clause) {
    if (clause == "*") return true;
    const auto n = clause.find_first_not_of("=<>~^");
    if (n == clause.npos) return false;
    const auto op = clause.substr(0, n);
    Version minimum{};
    if (!parse(clause.substr(n), minimum)) return false;
    if (!supplied)
        return op.empty() || op == "=" || op == ">=" || op == "<=" || op == ">" ||
               op == "<" || op == "~" || op == "^";
    const auto& actual = *supplied;
    if (op.empty() || op == "=") return actual == minimum;
    if (op == ">=") return actual >= minimum;
    if (op == "<=") return actual <= minimum;
    if (op == ">") return actual > minimum;
    if (op == "<") return actual < minimum;
    if (actual < minimum || actual[0] != minimum[0]) return false;
    if (op == "~") return actual[1] == minimum[1];
    if (op != "^") return false;
    // Compare the fixed prefix instead of incrementing a possibly maximal component.
    if (minimum[0]) return true;
    return minimum[1] ? actual[1] == minimum[1] : actual == minimum;
}

bool check(const Version* actual, std::string_view range) {
    constexpr std::string_view space = " \t\r\n";
    bool any = false;
    while (true) {
        const auto start = range.find_first_not_of(space);
        if (start == range.npos) return any;
        range.remove_prefix(start);
        const auto end = range.find_first_of(space);
        if (!accepts(actual, range.substr(0, end))) return false;
        if (end == range.npos) return true;
        any = true;
        range.remove_prefix(end);
    }
}

} // namespace

bool valid_range(const std::string& range) {
    return check(nullptr, range);
}

bool matches(const std::string& version, const std::string& range) {
    Version value{};
    return parse(version, value) && check(&value, range);
}

} // namespace pal4::mods
