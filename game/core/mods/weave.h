#pragma once
#include <cstdint>
#include <exception>
#include <limits>
#include <type_traits>

namespace pal4::mods::weave {
enum class Kind : std::uint8_t { none, boolean, signed_integer, unsigned_integer, floating };
struct Value {
    Kind kind{Kind::none}; std::uint8_t bits{};
    union { std::int64_t signedValue; std::uint64_t unsignedValue; double floatingValue; };
    constexpr Value() noexcept : unsignedValue{} {}
};
// Callbacks must not throw, block, retain stack references, or recursively
// invoke untrusted callbacks without a runtime-owned reentrancy policy.
struct Callbacks {
    bool (*enabled)(std::uint64_t) noexcept{};
    void (*enter)(std::uint64_t) noexcept{};
    void (*argument)(std::uint64_t,std::uint32_t,Value&) noexcept{};
    bool (*replace)(std::uint64_t,Value&) noexcept{};
    void (*result)(std::uint64_t,Value&) noexcept{};
    void (*exit)(std::uint64_t,bool unwinding) noexcept{};
};
inline thread_local const Callbacks* callbacks=nullptr;

template<class T> constexpr Value Pack(T value) noexcept {
    Value out;out.bits=sizeof(T)*8;
    if constexpr(std::is_same_v<T,bool>){out.kind=Kind::boolean;out.unsignedValue=value;}
    else if constexpr(std::is_floating_point_v<T>){out.kind=Kind::floating;out.floatingValue=static_cast<double>(value);}
    else if constexpr(std::is_signed_v<T>){out.kind=Kind::signed_integer;out.signedValue=static_cast<std::int64_t>(value);}
    else {out.kind=Kind::unsigned_integer;out.unsignedValue=static_cast<std::uint64_t>(value);}
    return out;
}
template<class T> constexpr bool Unpack(const Value& v,T& value) noexcept {
    if(v.bits!=sizeof(T)*8)return false;
    if constexpr(std::is_same_v<T,bool>){if(v.kind!=Kind::boolean || v.unsignedValue>1)return false;value=v.unsignedValue!=0;}
    else if constexpr(std::is_floating_point_v<T>){if(v.kind!=Kind::floating || !(v.floatingValue>=-(std::numeric_limits<T>::max)() && v.floatingValue<=(std::numeric_limits<T>::max)()))return false;value=static_cast<T>(v.floatingValue);}
    else if constexpr(std::is_signed_v<T>){if(v.kind!=Kind::signed_integer || v.signedValue<(std::numeric_limits<T>::min)() || v.signedValue>(std::numeric_limits<T>::max)())return false;value=static_cast<T>(v.signedValue);}
    else {if(v.kind!=Kind::unsigned_integer || v.unsignedValue>(std::numeric_limits<T>::max)())return false;value=static_cast<T>(v.unsignedValue);}
    return true;
}
class Frame {
    std::uint64_t id_; const Callbacks* cb_{}; int exceptions_{}; bool completed_{};
public:
    constexpr explicit Frame(std::uint64_t id) noexcept : id_(id) {
        if(!std::is_constant_evaluated()){
            auto* cb=callbacks;if(cb && cb->enabled && cb->enabled(id)){cb_=cb;exceptions_=std::uncaught_exceptions();if(cb_->enter)cb_->enter(id_);}
        }
    }
    Frame(const Frame&)=delete;Frame& operator=(const Frame&)=delete;
    constexpr explicit operator bool()const noexcept{return cb_!=nullptr;}
    template<class T> constexpr void argument(std::uint32_t index,T& value)const noexcept {
        static_assert(std::is_arithmetic_v<T> && !std::is_const_v<T>);
        if(cb_ && cb_->argument){auto v=Pack(value);cb_->argument(id_,index,v);(void)Unpack(v,value);}
    }
    template<class T> constexpr bool replace(T& value) noexcept {
        if(!cb_ || !cb_->replace)return false;auto v=Pack(value);
        if(!cb_->replace(id_,v) || !Unpack(v,value))return false;
        return true;
    }
    constexpr bool replaceVoid() noexcept {
        if(!cb_ || !cb_->replace)return false;Value v;return cb_->replace(id_,v) && v.kind==Kind::none;
    }
    template<class T> constexpr T result(T value) noexcept {
        if(cb_ && cb_->result){auto v=Pack(value);cb_->result(id_,v);(void)Unpack(v,value);}completed_=true;return value;
    }
    constexpr void resultVoid() noexcept {if(cb_ && cb_->result){Value v;cb_->result(id_,v);}completed_=true;}
    constexpr ~Frame() noexcept {
        if(cb_){const bool unwind=std::uncaught_exceptions()>exceptions_;
            if(!unwind && !completed_ && cb_->result){Value v;cb_->result(id_,v);}
            if(cb_->exit)cb_->exit(id_,unwind);}
    }
};
}
