#pragma once
#include "atlas_index.h"
#include <memory>
#include <unordered_map>

namespace pal4::rmlui {
// Each Rml handle owns one region; multiple regions may share one GPU page.
// A weak page cache keeps the GPU resource alive only while it is in use.
template <class Page> class AtlasTextureCache {
public:
    struct Texture {
        std::shared_ptr<Page> page;
        float u{}, v{}, du{1}, dv{1};
        Rml::Vector2f Map(Rml::Vector2f uv) const { return {u + uv.x * du, v + uv.y * dv}; }
    };
    Rml::TextureHandle Add(std::shared_ptr<Page> page) {
        auto texture = std::make_unique<Texture>();
        texture->page = std::move(page);
        return Insert(std::move(texture));
    }
    template <class CreatePage> Rml::TextureHandle AddRegion(const AtlasRegion& region, CreatePage&& create) {
        auto page = pages_[region.page].lock();
        if (!page) {
            page = create(region.page);
            if (!page)
                throw std::runtime_error("missing UI atlas page");
            ValidateAtlasRegion(region, page->width, page->height);
            pages_[region.page] = page;
        } else {
            ValidateAtlasRegion(region, page->width, page->height);
        }
        auto texture = std::make_unique<Texture>();
        texture->page = std::move(page);
        texture->u = float(region.x) / texture->page->width;
        texture->v = float(region.y) / texture->page->height;
        texture->du = float(region.width) / texture->page->width;
        texture->dv = float(region.height) / texture->page->height;
        if (region.mirror) {
            texture->u += texture->du;
            texture->du = -texture->du;
        }
        return Insert(std::move(texture));
    }
    Texture* Find(Rml::TextureHandle handle) const {
        const auto it = textures_.find(handle);
        return it == textures_.end() ? nullptr : it->second.get();
    }
    void Erase(Rml::TextureHandle handle) { textures_.erase(handle); }
    void Clear() {
        textures_.clear();
        pages_.clear();
    }
    std::size_t Size() const { return textures_.size(); }

private:
    Rml::TextureHandle Insert(std::unique_ptr<Texture> texture) {
        const auto handle = reinterpret_cast<Rml::TextureHandle>(texture.get());
        textures_.emplace(handle, std::move(texture));
        return handle;
    }
    std::unordered_map<Rml::TextureHandle, std::unique_ptr<Texture>> textures_;
    std::unordered_map<std::string, std::weak_ptr<Page>> pages_;
};
} // namespace pal4::rmlui
