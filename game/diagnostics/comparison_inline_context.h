#pragma once
#include <cstdint>
#include <cstdlib>

namespace pal4 {
struct ComparisonInlineContext {
    std::uintptr_t owner{};
    std::uint32_t child{},flags{},child_state{};
};
inline thread_local ComparisonInlineContext comparison_inline_context;
inline bool ComparisonInlineContextEnabled(){
    static const bool enabled=std::getenv("PAL4_COMPARE_SCRIPTED_INPUT") &&
        std::getenv("PAL4_COMPARE_CRT_TRACE") && std::getenv("PAL4_COMPARE_INLINE_CONTEXT");
    return enabled;
}
// Observes the actual610850 EffectObject update owner, never a task register.
// Disabled scopes neither read game memory nor replace an enclosing context.
class ComparisonInlineContextScope final {
public:
    template<class Reader>
    ComparisonInlineContextScope(bool enabled,std::uintptr_t owner,Reader read):enabled_(enabled){
        if(!enabled_)return;
        previous_=comparison_inline_context;
        const auto child=read(owner+92u);
        // Pack only initialized fields: active+4, pause+11, running+6, wait+7.
        const auto flags=(read(owner+4u)&0xffff00ffu)|((read(owner+8u)>>24u)<<8u);
        const auto child_state=child ? read(static_cast<std::uintptr_t>(child)+8u) : 0u;
        comparison_inline_context={owner,child,flags,child_state};
    }
    ~ComparisonInlineContextScope(){if(enabled_)comparison_inline_context=previous_;}
    ComparisonInlineContextScope(const ComparisonInlineContextScope&)=delete;
    ComparisonInlineContextScope& operator=(const ComparisonInlineContextScope&)=delete;
private:
    bool enabled_{};
    ComparisonInlineContext previous_{};
};
} // namespace pal4
