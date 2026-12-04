#pragma once
#include <array>
namespace pal4::portable {
struct PoetrySnapshot {
    unsigned index{};
    bool presented{}, document_open{}, enabled{true};
    std::array<float,28> alpha{};
};
// The game owns reveal, pause and fade timing. A backend only presents the
// original images and applies scalar properties; no script/window pointer crosses.
class PoetryView {
public:
    virtual ~PoetryView() = default;
    virtual void SetEnabled(bool) = 0;
    virtual void SetLetterAlpha(unsigned, float) = 0;
    virtual float LetterAlpha(unsigned) = 0;
    virtual void SetPresented(bool) = 0;
    virtual PoetrySnapshot Snapshot() const = 0;
    virtual std::array<float,4> LetterRectangle(unsigned) = 0; // Source design pixels.
    virtual void Draw(float) = 0;
};
}
