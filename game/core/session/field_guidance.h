#pragma once
namespace pal4::portable {
struct ChapterHost;
// Borrowed only during the player frame. A blocked or manual frame always
// revokes the current destination before the controller handles that input.
struct FieldGuidance {
    virtual bool advance(ChapterHost&,float)=0;
    virtual void cancel() noexcept=0;
    // Set for one solver step. Apply after the existing native speed hook so
    // an effectful TS/Wasm speed decorator is neither sampled nor run twice.
    float velocityLimit{};
    virtual ~FieldGuidance()=default;
    static inline thread_local FieldGuidance* current{};
};
}
