// Compare actool's actual phone/tablet rasters with the supplied artwork.
// Downsampling both allows for different resamplers and embedded color profiles.
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

using Pixels = std::array<unsigned char, 32 * 32 * 4>;

static Pixels thumbnail(const char *path, size_t size) {
    auto data = CGDataProviderCreateWithFilename(path);
    assert(data);
    auto source = CGImageSourceCreateWithDataProvider(data, nullptr);
    assert(source);
    auto image = CGImageSourceCreateImageAtIndex(source, 0, nullptr);
    assert(image && CGImageGetWidth(image) == size && CGImageGetHeight(image) == size);
    Pixels pixels{};
    auto rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto ctx = CGBitmapContextCreate(pixels.data(), 32, 32, 8, 32 * 4, rgb, kCGImageAlphaPremultipliedLast);
    assert(ctx);
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, 32, 32), image);
    CGContextRelease(ctx);
    CGColorSpaceRelease(rgb);
    CGImageRelease(image);
    CFRelease(source);
    CGDataProviderRelease(data);
    return pixels;
}

int main(int argc, char **argv) {
    assert(argc == 4);
    const auto art = thumbnail(argv[1], 1024);
    for (int arg = 2; arg <= 3; ++arg) {
        const auto packaged = thumbnail(argv[arg], arg == 2 ? 120 : 152);
        double delta = 0;
        for (size_t i = 0; i < art.size(); ++i)
            delta += std::abs(int(art[i]) - int(packaged[i]));
        delta /= art.size();
        std::printf("%s: mean channel difference %.2f / 255\n", argv[arg], delta);
        if (delta > 12) return 1;
    }
}
