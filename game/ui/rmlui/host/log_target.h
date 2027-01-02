#pragma once
#include <iosfwd>
#include <string>
#include <utility>

namespace pal4::rmlui {
// Paths are owned, including temporary strings from path.string(). A borrowed
// stream must outlive HostRuntime, including RmlUi shutdown diagnostics.
struct LogTarget {
    std::string path;
    std::ostream* stream{};

    LogTarget()=default;
    LogTarget(std::string filename):path(std::move(filename)){}
    LogTarget(const char* filename):path(filename){}
    LogTarget(std::ostream& output) noexcept:stream(&output){}
};
}
