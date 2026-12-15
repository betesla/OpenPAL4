#pragma once
#include <array>
#include <filesystem>
#include <memory>
#include <string>
namespace rw {struct Texture;}
namespace pal4::portable {struct Texture;struct RenderCamera;}
namespace pal4::vulkan {
// Local to a single static scene, between its texture registration and retirement.
// Only compiled by the opt-in Windows material experiment.
class MaterialStudy {
public:
    enum class Mode { original, baked, flat, pbr };
    struct Layer { rw::Texture* base{}; rw::Texture* detail{}; };
    explicit MaterialStudy(const std::filesystem::path& root);
    ~MaterialStudy();
    MaterialStudy(const MaterialStudy&)=delete;
    MaterialStudy& operator=(const MaterialStudy&)=delete;
    static MaterialStudy* Current() noexcept;
    void Register(const portable::Texture&,const std::string&);
    using Upload=rw::Texture*(*)(const portable::Texture&);
    void Attach(const portable::Texture&,rw::Texture*,Upload);
    void Verify() const;
    Layer Select(rw::Texture*) const;
    Mode mode{Mode::original};
    std::array<float,3> sunView{};
    std::array<float,2> tangent{};
    std::size_t matched{};
private:
    struct Impl;
    std::unique_ptr<Impl> data_;
};
}
