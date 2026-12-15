#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::portable {

struct SceneCgDimensions { int width{}, height{}; };

class ISceneCgBackend {
public:
    virtual ~ISceneCgBackend() = default;
    virtual bool SupportsOldTv() const = 0;
    virtual SceneCgDimensions Dimensions() const = 0;
    virtual bool LoadOldTv(std::span<const std::uint8_t> source,
                           std::uint32_t configuration) = 0;
    virtual bool CaptureWorld() = 0;
    virtual bool DrawOldTv() = 0;
    virtual bool SupportsInvert() const { return false; }
    virtual bool LoadInvert(std::span<const std::uint8_t>,std::uint32_t) { return false; }
    virtual bool DrawInvert() { return false; }
    virtual bool SupportsBlur() const { return false; }
    virtual bool LoadBlur(std::span<const std::uint8_t>,std::uint32_t) { return false; }
    virtual bool DrawBlur() { return false; }
    virtual bool LoadTimed() { return false; }
    virtual bool CaptureTimed(std::size_t) { return false; }
    virtual bool DrawTimed(std::size_t,std::uint8_t) { return false; }
    virtual void ReleaseTimed() {}
    virtual void Release() = 0;
    virtual void Abandon() = 0;
};

class SceneCg final {
public:
    using ReadResource = std::function<bool(std::string_view, std::vector<std::uint8_t>&)>;
    SceneCg(ReadResource read, ISceneCgBackend& backend);
    ~SceneCg();
    SceneCg(const SceneCg&) = delete;
    SceneCg& operator=(const SceneCg&) = delete;
    bool Play(std::int32_t script_index);
    void SetFrameElapsed(double elapsed);
    void Stop();
    bool Render();
    void Close();
    void Abandon();
    bool Active() const;
    std::string_view Diagnostic() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace pal4::portable
