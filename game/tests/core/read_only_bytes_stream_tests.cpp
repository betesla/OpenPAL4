#include "core/resources/read_only_bytes_stream.h"
#include <array>
#include <stdexcept>
#include <ios>
int main() {
    using pal4::portable::ReadOnlyBytesStream;
    const auto check=[](bool ok){ if (!ok) throw std::logic_error("byte stream contract"); };
    const std::array<std::uint8_t,4> data{'a','b','c','d'};
    ReadOnlyBytesStream input(data);
    check(input.get() == 'a');
    input.seekg(-1, std::ios::end); check(input.get() == 'd');
    input.seekg(1, std::ios::beg); check(input.tellg() == 1);
    input.seekg(1, std::ios::cur); check(input.get() == 'c');
    input.seekg(1, std::ios::end); check(input.fail());
    input.clear(); input.seekg(-1, std::ios::beg); check(input.fail());
    ReadOnlyBytesStream empty(std::span<const std::uint8_t>{});
    empty.seekg(0, std::ios::end); check(empty.tellg() == 0);
    check(empty.get() == std::char_traits<char>::eof());
}
