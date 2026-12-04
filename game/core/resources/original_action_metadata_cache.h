#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable {
class OriginalActionMetadataCache {
public:
    using Loader=std::function<std::optional<std::vector<std::uint8_t>>() >;
    static constexpr std::size_t byte_limit=512u*1024u;
    static constexpr std::size_t entry_limit=256;

    std::optional<std::vector<std::uint8_t>> Read(std::string_view member,const Loader& load);
    void Clear() noexcept;
    void WriteReport(std::ostream& output) const;

private:
    struct Entry {std::vector<std::uint8_t> bytes;std::uint64_t last_use{};};
    std::map<std::string,Entry,std::less<>> entries_;
    std::size_t bytes_{};
    std::uint64_t clock_{},hits_{},misses_{},source_reads_{},source_bytes_{},insertions_{},evictions_{};
};
}
