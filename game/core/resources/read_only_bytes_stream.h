#pragma once
#include <cstdint>
#include <istream>
#include <limits>
#include <span>
#include <streambuf>

namespace pal4::portable {
// Non-owning input stream. The bytes must outlive this object and its reads.
class ReadOnlyBytesBuf final : public std::streambuf {
public:
    explicit ReadOnlyBytesBuf(std::span<const std::uint8_t> bytes) {
        // setg requires mutable pointers but this class never exposes a write path.
        char* begin = bytes.empty() ? &empty_ : const_cast<char*>(reinterpret_cast<const char*>(bytes.data()));
        setg(begin, begin, begin + bytes.size());
    }
protected:
    pos_type seekoff(off_type offset, std::ios_base::seekdir direction,
                     std::ios_base::openmode mode) override {
        if (!(mode & std::ios_base::in) || (mode & std::ios_base::out)) return pos_type(off_type(-1));
        const auto length = egptr() - eback();
        const auto base = direction == std::ios_base::beg ? 0 :
                          direction == std::ios_base::cur ? gptr() - eback() :
                          direction == std::ios_base::end ? length : -1;
        if (base < 0 || offset < -base || offset > length - base) return pos_type(off_type(-1));
        const auto position = base + offset;
        setg(eback(), eback() + position, egptr());
        return pos_type(position);
    }
    pos_type seekpos(pos_type position, std::ios_base::openmode mode) override {
        return seekoff(off_type(position), std::ios_base::beg, mode);
    }
private:
    char empty_{};
};
class ReadOnlyBytesStream final : public std::istream {
public:
    explicit ReadOnlyBytesStream(std::span<const std::uint8_t> bytes)
        : std::istream(nullptr), buffer_(bytes) { rdbuf(&buffer_); }
    ReadOnlyBytesStream(const ReadOnlyBytesStream&) = delete;
    ReadOnlyBytesStream& operator=(const ReadOnlyBytesStream&) = delete;
private:
    ReadOnlyBytesBuf buffer_;
};
}
