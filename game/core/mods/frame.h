#pragma once
// Type-erased stack views. Nothing in this header depends on JSON, a VM or a
// particular DLL's STL. The wire boundary lives in app/mods/frame_bridge.cpp.
#include <cstdint>
#include <exception>
#include <type_traits>
#include <utility>
#include <string>
#include <string_view>
#include <array>
#include <vector>
#include <optional>
#include <memory>
#include <variant>

namespace pal4::mods::v2 {
enum class Kind : unsigned char { empty,boolean,sint,uint,real,text,view,object,sequence,optional,opaque,choice,unit,borrow,optionalText };
struct Visitor;
struct Slot {
    Kind kind{};
    unsigned char bytes{};
    bool writable{},borrowed{};
    void* address{};
    void (*visit)(void*,Visitor&){};
    void (*dispose)(void*){};
};
struct Frame {
    std::uint64_t id;
    Slot self;
    Slot* args;
    unsigned count;
    Slot result;
    void* context;
    void (*original)(void*);
    bool called{};
};
struct Callbacks {
    bool (*enabled)(std::uint64_t) noexcept;
    void (*invoke)(Frame&);
};
inline thread_local const Callbacks* events{};
inline constexpr bool enabled(std::uint64_t id) noexcept {
    return !std::is_constant_evaluated() && events && events->enabled(id);
}
template<class T> Slot bind(T& input,bool borrow=false) noexcept;
struct Visitor {
    virtual void field(const char*,Slot)=0;
    virtual bool method(const char*,unsigned,bool)=0;
    virtual void argument(unsigned,Slot)=0;
    virtual void output(Slot)=0;
    virtual bool creating() const=0;
    virtual void length(std::size_t)=0;
    virtual std::size_t requested(std::size_t)=0;
    template<class T> void make() {
        if constexpr(std::is_default_constructible_v<T> && std::is_destructible_v<T> && !std::is_abstract_v<T>){
            auto p=std::make_unique<T>();
            Slot s=::pal4::mods::v2::bind(*p,true);
            s.dispose=[](void* ptr){delete static_cast<T*>(ptr);};
            output(s);
            (void)p.release();
        }
    }
protected:
    ~Visitor()=default;
};
template<class T> struct Elements {static constexpr int kind=0;};
template<class T,std::size_t N> struct Elements<std::array<T,N>>{static constexpr int kind=1;};
template<class T> struct Elements<std::vector<T>>{static constexpr int kind=std::is_same_v<T,bool>?0:2;};
template<class T> struct Elements<std::optional<T>>{static constexpr int kind=3;};
template<class... T> struct Elements<std::variant<T...>>{static constexpr int kind=4;};
template<class A,class B> struct Elements<std::pair<A,B>>{static constexpr int kind=5;};

template<class V, std::size_t... I>
void choose(V& value,std::size_t n,std::index_sequence<I...>){
    auto activate=[&]<std::size_t J>(){
        if constexpr(std::is_default_constructible_v<std::variant_alternative_t<J,V>>)
            if(n==J && n!=value.index())value.template emplace<J>();
    };
    (activate.template operator()<I>(),...);
}

template<class T> Slot bind(T& input,bool borrow) noexcept {
    using U=std::remove_cv_t<T>;
    Slot s{};
    if constexpr(std::is_volatile_v<T> || !std::is_object_v<U>)return s;
    else {
        s.writable=!std::is_const_v<T>;
        s.address=const_cast<U*>(std::addressof(input));
        if constexpr(std::is_arithmetic_v<U> || std::is_enum_v<U>){
            s.bytes=sizeof(U);
            if constexpr(std::is_same_v<U,bool>)s.kind=Kind::boolean;
            else if constexpr(std::is_floating_point_v<U>)s.kind=Kind::real;
            else if constexpr(std::is_enum_v<U>)s.kind=std::is_signed_v<std::underlying_type_t<U>>?Kind::sint:Kind::uint;
            else s.kind=std::is_signed_v<U>?Kind::sint:Kind::uint;
        }else if constexpr(std::is_same_v<U,std::string>)s.kind=Kind::text;
        else if constexpr(std::is_same_v<U,std::string_view>){s.kind=Kind::view;s.writable=false;}
        else if constexpr(std::is_same_v<U,std::monostate>)s.kind=Kind::unit;
        else if constexpr(Elements<U>::kind==4){
            s.kind=Kind::choice;
            s.visit=[](void* p,Visitor& v){
                auto& a=*static_cast<U*>(p);
                constexpr auto count=std::variant_size_v<U>;
                v.length(count);
                const auto n=v.requested(a.index());
                if(n>=count)return;
                choose(a,n,std::make_index_sequence<count>{});
                if(a.index()==n)std::visit([&](auto& e){v.field("",::pal4::mods::v2::bind(e));},a);
            };
        }else if constexpr(Elements<U>::kind==5){
            s.kind=Kind::sequence;
            s.visit=[](void* p,Visitor& v){
                auto& a=*static_cast<U*>(p);
                v.length(2);
                v.field("",::pal4::mods::v2::bind(a.first));
                v.field("",::pal4::mods::v2::bind(a.second));
            };
        }else if constexpr(Elements<U>::kind!=0){
            s.kind=Elements<U>::kind==3?Kind::optional:Kind::sequence;
            s.visit=[](void* p,Visitor& v){
                auto& a=*static_cast<U*>(p);
                if constexpr(Elements<U>::kind==3){
                    v.length(a?1:0);
                    auto n=v.requested(a?1:0);
                    if(!n && a)a.reset();
                    if constexpr(std::is_default_constructible_v<typename U::value_type>)if(n && !a)a.emplace();
                    if(a)v.field("",::pal4::mods::v2::bind(*a));
                }else{
                    v.length(a.size());
                    auto n=v.requested(a.size());
                    if constexpr(Elements<U>::kind==2 && std::is_default_constructible_v<typename U::value_type> &&
                                 std::is_move_constructible_v<typename U::value_type>){
                        if(n!=a.size())a.resize(n);
                    }else (void)n;
                    for(auto& el:a)v.field("",::pal4::mods::v2::bind(el));
                }
            };
        }else if constexpr(requires(U& u,Visitor& v){u.pal4ReflectV2(v);}){
            s.kind=Kind::object;s.borrowed=borrow;
            s.visit=[](void* p,Visitor& v){static_cast<U*>(p)->pal4ReflectV2(v);};
        }else {s.kind=Kind::opaque;s.writable=false;}
        return s;
    }
}
template<class T> Slot self(T* ptr) noexcept {return ptr?::pal4::mods::v2::bind(*ptr,true):Slot{};}

// Only C++ can construct an alternative. The guest sees a parameter index,
// never an address. References cannot escape via a frame-owned temporary.
struct Borrow {
    int selected{-1};
    Slot original;
    const unsigned* permitted{};
    std::size_t count{};
};
template<class R> struct Source {
    using P=std::conditional_t<std::is_reference_v<R>,std::add_pointer_t<std::remove_reference_t<R>>,R>;
    unsigned index;
    P pointer;
};
template<class R,class F>
R borrowed(std::uint64_t id,Slot owner,Slot* args,unsigned count,F& body,
           std::initializer_list<Source<R>> alternatives){
    using P=typename Source<R>::P;
    static_assert(std::is_lvalue_reference_v<R> || std::is_pointer_v<R>);
    unsigned indices[64]{};
    Borrow b{-1,{},indices,alternatives.size()};
    if(alternatives.size()>64)return body();
    unsigned k=0;
    for(const auto& a:alternatives)indices[k++]=a.index;
    struct Inputs {F& call;Borrow& borrow;P original{};} data{body,b};
    Slot result{Kind::borrow,0,alternatives.size()!=0,true,&b};
    Frame f{id,owner,args,count,result,&data,[](void* p){
        auto& in=*static_cast<Inputs*>(p);
        in.borrow.selected=-1;
        if constexpr(std::is_lvalue_reference_v<R>)in.original=std::addressof(in.call());
        else in.original=in.call();
        if constexpr(std::is_lvalue_reference_v<R> && !std::is_pointer_v<std::remove_reference_t<R>>)
            in.borrow.original=::pal4::mods::v2::self(in.original);
    }};
    events->invoke(f);
    P output=data.original;
    for(const auto& a:alternatives)if(b.selected==static_cast<int>(a.index))output=a.pointer;
    if constexpr(std::is_lvalue_reference_v<R>)return *output;
    else return output;
}
// An empty return is witnessed in the native implementation. The only
// writable wire value is false. Keep the payload alive until the frame commits:
// a failed after-hook restores the presence bit, not a copy of a native owner.
template<class R,class F>
R nullable_result(std::uint64_t id,Slot owner,Slot* args,unsigned count,F& body){
    static_assert(std::is_default_constructible_v<R> && std::is_move_constructible_v<R>);
    struct Inputs {F& call;std::optional<R> storage;bool present;};
    Inputs data{body,{},false};
    Frame f{id,owner,args,count,::pal4::mods::v2::bind(data.present),&data,[](void* p){
        auto& in=*static_cast<Inputs*>(p);
        in.storage.emplace(in.call());
        in.present=static_cast<bool>(*in.storage);
    }};
    events->invoke(f);
    // An aliasing shared_ptr can own a control block even with get()==nullptr.
    if(data.storage && (data.present || !static_cast<bool>(*data.storage)))return std::move(*data.storage);
    return R{};
}
template<class R,class F>
R invoke(std::uint64_t id,Slot owner,Slot* args,unsigned count,F& body){
    // A continuation never crosses the DLL boundary. It executes once on the
    // originating thread, inside the caller's normal C++ exception domain.
    if constexpr(std::is_void_v<R>){
        Frame f{id,owner,args,count,{},&body,[](void* p){(*static_cast<F*>(p))();}};
        events->invoke(f);
        return;
    }else{
        R result{};
        struct Inputs {F& call;R& out;} data{body,result};
        auto sink=::pal4::mods::v2::bind(result);
        if constexpr(std::is_same_v<R,std::string_view>)sink.writable=true;
        Frame f{id,owner,args,count,sink,&data,[](void* p){
            auto& in=*static_cast<Inputs*>(p);in.out=in.call();
        }};
        events->invoke(f);
        return result;
    }
}
inline void lifecycle(std::uint64_t id,Slot object) noexcept {
    if(enabled(id)){
        Frame f{id,object,nullptr,0,{},nullptr,[](void*){}};
        try{events->invoke(f);}catch(...){}
    }
}
struct Constructed {
    std::uint64_t id;
    Slot object;
    int exceptions=enabled(id)?std::uncaught_exceptions():-1;
    ~Constructed(){if(exceptions>=0 && std::uncaught_exceptions()==exceptions)lifecycle(id,object);}
};
} // namespace pal4::mods::v2
