#pragma once
#include <mpv/client.h>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
namespace pal4::sdl_game {
// libmpv公开只读流回调；生命周期覆盖播放器及解码线程。
class MovieStream {
public:
    MovieStream(std::string package,std::string member);
    explicit MovieStream(std::vector<std::uint8_t> bytes);
    ~MovieStream();
    void Bind(mpv_handle*);
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
