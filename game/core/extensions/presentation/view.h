#pragma once
#include "core/combat/native_combat_sequence.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::presentation {
struct Point {float x{},y{};};
struct Rect {float left{},top{},right{},bottom{};};
// Always use the actual staged sequence, never the inventory party or
// last frame's progress. Detached/dead actors disappear on the next copy.
struct TurnMarker {
    std::uint32_t actor{},slot{};
    bool player{};
    float progress{};
    Point screen;
};
class Canvas {
public:
    Canvas(int pixelWidth,int pixelHeight,float logicalWidth=800,float logicalHeight=600);
    Point Project(Point logical) const;
    std::optional<Point> Unproject(Point pixel) const;
    bool Hit(Rect logical,Point pixel,bool visible,bool interactive) const;
private:
    float scale_{},x_{},y_{},width_{},height_{};
};
std::vector<TurnMarker> ProjectTurns(const NativeCombatSequence&,const Canvas&,Rect lane,bool visible);
std::optional<std::string> ResolveFont(std::span<const std::string> fonts,char32_t codepoint,
    const std::function<bool(std::string_view,char32_t)>& supports);

using Position=std::array<float,3>;
struct Ray {Position nearPoint,farPoint;};
// Column-major inverse view projection, top-left screen origin, VK depth [0,1].
std::optional<Ray> ScreenRay(Point pixel,int width,int height,const std::array<float,16>& inverse);
class Navigation {
public:
    using Query=std::function<std::vector<Position>(const Ray&)>;
    bool Click(const std::optional<Ray>&,const Query&);
    void Cancel() noexcept {route_.clear();++revision_;}
    std::span<const Position> Route() const noexcept {return route_;}
    std::uint64_t Revision() const noexcept {return revision_;}
private:
    std::vector<Position> route_;
    std::uint64_t revision_{};
};

enum class ImageFormat {bmp,png,jpeg};
struct Pixels {
    int width{},height{};
    std::span<const std::uint8_t> rgba;
    bool withHud{};
};
using EncodeFrame=std::function<std::vector<std::uint8_t>(ImageFormat,const Pixels&)>;
// The host, never a package, chooses the authorized output directory and
// optional codecs. A take owns a new directory; a failed frame can be retried.
class FrameRecorder {
public:
    explicit FrameRecorder(const std::filesystem::path& directory,EncodeFrame encoder={});
    std::filesystem::path Write(std::uint64_t frame,const Pixels&,ImageFormat=ImageFormat::bmp);
    std::uint64_t Count() const noexcept {return count_;}
    const std::filesystem::path& Directory() const noexcept {return directory_;}
private:
    std::filesystem::path directory_;
    EncodeFrame encoder_;
    std::uint64_t last_{},count_{};
};
} // namespace pal4::presentation
