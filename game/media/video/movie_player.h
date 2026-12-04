#pragma once
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace pal4::sdl_game {
using MovieFrameSink = std::function<void(std::span<const std::uint8_t>,int,int)>;
class MoviePlayer {
public:
 virtual ~MoviePlayer() = default;
 virtual void Poll(std::ostream&) = 0;
 virtual void Pause(bool) = 0;
 virtual void SetSpeed(double) = 0;
 virtual void Draw(int,int,const MovieFrameSink&) = 0;
 virtual std::string Error() const = 0;
 bool loaded{},ended{}; unsigned frames{}; double position{};
};
std::unique_ptr<MoviePlayer> OpenMoviePlayer(const std::string&,const std::string&, bool, std::vector<std::uint8_t>, std::string_view);
}
