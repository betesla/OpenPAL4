#pragma once
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <utility>
#include <vector>

namespace pal4::portable {
// Scene descriptions, actor instances and renderers copy Texture by value.
// Sampling is immutable; a mask or decoder must explicitly request a private
// buffer. Never retain the mutable reference across a copy of TexturePixels.
class TexturePixels {
public:
    using Bytes = std::vector<std::uint8_t>;
    TexturePixels() = default;
    TexturePixels(Bytes bytes) : bytes_(std::make_shared<Bytes>(std::move(bytes))) {}
    TexturePixels(std::initializer_list<std::uint8_t> bytes) : TexturePixels(Bytes(bytes)) {}
    const Bytes& Read() const noexcept {
        static const Bytes empty;
        return bytes_ ? *bytes_ : empty;
    }
    Bytes& Edit() {
        if (!bytes_) bytes_ = std::make_shared<Bytes>();
        else if (bytes_.use_count() != 1) bytes_ = std::make_shared<Bytes>(*bytes_);
        return *bytes_;
    }
    const std::uint8_t* data() const noexcept { return Read().data(); }
    std::size_t size() const noexcept { return Read().size(); }
    std::size_t capacity() const noexcept { return Read().capacity(); }
    bool empty() const noexcept { return Read().empty(); }
    auto begin() const noexcept { return Read().begin(); }
    auto end() const noexcept { return Read().end(); }
    std::uint8_t operator[](std::size_t i) const noexcept { return Read()[i]; }
    void resize(std::size_t count, std::uint8_t value = 0) { Edit().resize(count, value); }
    friend bool operator==(const TexturePixels& a, const TexturePixels& b) {
        return a.bytes_ == b.bytes_ || a.Read() == b.Read();
    }
private:
    std::shared_ptr<Bytes> bytes_;
};
}
