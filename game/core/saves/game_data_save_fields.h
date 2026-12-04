#pragma once
#include <cstdint>
#include <string>

namespace pal4::detail {
// Shared field walk from IDA 5C2F60 / 5C3370. The caller supplies real state
// access; neither a native object address nor a host pointer enters the format.
template<class Entries, class Write>
void WriteGameDataEntries(Entries entry, Write write) {
    for (unsigned i=0; i<71; ++i) write("dataInt"+std::to_string(i), entry(i));
}

template<class Read, class Entries>
void ReadGameDataEntries(Read read, Entries entry) {
    for (unsigned i=0; i<71; ++i) {
        const auto fallback=((i>=8 && i<21) || i==26)?1u:0u;
        entry(i, read("dataInt"+std::to_string(i), fallback));
    }
}
} // namespace pal4::detail
