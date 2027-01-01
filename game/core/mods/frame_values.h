#pragma once
// P3 lossless result projections. Only opted-in call sites include this header.
// A separate wire visitor preserves every field without changing the P2
// reflection surface used by old argument/object hooks.
#include "core/mods/frame.h"
#include <cmath>
#include <bit>
#include <stdexcept>

namespace pal4::portable {struct CombatViewAction;struct EffectRenderState;}

namespace pal4::mods::v2::values {
// Only for a witnessed std::optional<std::string_view> value return. A native
// view may be borrowed from an existing dictionary. Never re-intern it when a
// hook observes, fails, or writes the very same bytes. Edits live until commit.
struct OptionalText {
    std::optional<std::string_view> native;
    std::optional<std::string> pending;
    bool edited{};
    unsigned writes{};
    void reset() noexcept { pending.reset();edited=false; }
    std::optional<std::string_view> read() const noexcept {
        if(!edited)return native;
        if(!pending)return std::nullopt;
        return std::string_view(*pending);
    }
};

template<class R,class F>
R optional_text(std::uint64_t id,Slot owner,Slot* args,unsigned count,F& body){
    static_assert(std::is_same_v<R,std::optional<std::string_view>>);
    owner.writable=false;
    for(unsigned i=0;i<count;++i)args[i].writable=false;
    struct Inputs {F& call;OptionalText text;} data{body,{}};
    Slot sink{Kind::optionalText,0,true,false,&data.text};
    Frame f{id,owner,args,count,sink,&data,[](void* p){
        auto& in=*static_cast<Inputs*>(p);
        in.text.reset();
        in.text.native=in.call();
    }};
    events->invoke(f);
    return data.text.native;
}

template<class Item>
struct Appearance {
    Item item{};
    void pal4ReflectV2(Visitor& visitor) {
        // No silent loss if a field is added, removed or stops being public.
        auto& [visible, color, uv, distance, modulate, preserve] = item;
        visitor.field("visible", ::pal4::mods::v2::bind(visible));
        visitor.field("color", ::pal4::mods::v2::bind(color));
        visitor.field("uv", ::pal4::mods::v2::bind(uv));
        visitor.field("sort_distance", ::pal4::mods::v2::bind(distance));
        visitor.field("modulate_material", ::pal4::mods::v2::bind(modulate));
        visitor.field("preserve_native_uv", ::pal4::mods::v2::bind(preserve));
    }
    bool valid() const noexcept {
        for (float value : item.color)
            if (!std::isfinite(value) || value < 0.f || value > 1.f) return false;
        for (const auto& matrix : item.uv)
            for (float value : matrix) if (!std::isfinite(value)) return false;
        return !item.sort_distance || std::isfinite(*item.sort_distance);
    }
};

template<class Item>
struct Floor {
    Item item{};
    void pal4ReflectV2(Visitor& visitor) {
        auto& [position, triangle] = item;
        visitor.field("position", ::pal4::mods::v2::bind(position));
        visitor.field("triangle", ::pal4::mods::v2::bind(triangle));
    }
};

inline void inputs(Slot* args, unsigned count) noexcept {
    for (unsigned i = 0; i < count; ++i) args[i].writable = false;
}


// A closed pair of labels plus a numeric token. Domain registrations are exact
// native types, not lists of functions, sites, controllers or storage addresses.
// Only a static table row can back an edited native string_view.
struct LabelPair {
    std::string_view kind,stage;
    bool targeted;
};

template<class R> struct TaggedDomain;
template<> struct TaggedDomain<::pal4::portable::CombatViewAction> {
    static constexpr LabelPair labels[]{
        {"","",false},
        {"attack","protect",true}, {"attack","approach",true},
        {"attack","perform",true}, {"attack","return",true},
        {"magic","perform",true},
        {"stunt","perform",true}, {"stunt","return",true},
        {"item","perform",true},
        {"defend","perform",false}, {"flee","perform",false}
    };
};

template<class R>
struct ClosedTags {
    static constexpr auto& labels=TaggedDomain<R>::labels;
    static_assert(labels[0].kind.empty() && labels[0].stage.empty() && !labels[0].targeted);
    const LabelPair* label=&labels[0];
    std::uint32_t target{};

    static const LabelPair* find(std::string_view kind,std::string_view stage,std::uint32_t id) noexcept {
        for(const auto& row:labels)
            if(kind==row.kind && stage==row.stage && (!id || row.targeted))return &row;
        return nullptr;
    }

    void pal4ReflectV2(Visitor& v){
        // A future, unregistered native pair remains opaque and unchanged.
        if(!label)throw std::invalid_argument("Unregistered native action");
        std::string k(label->kind),s(label->stage);
        std::uint32_t id=target;
        v.field("kind",::pal4::mods::v2::bind(k));
        v.field("stage",::pal4::mods::v2::bind(s));
        v.field("target",::pal4::mods::v2::bind(id));
        const auto* row=find(k,s,id);
        if(!row)throw std::invalid_argument("Invalid action labels or target");
        label=row;
        target=id;
    }
};

template<class R,class F>
R closed_tags(std::uint64_t id,Slot,Slot*,unsigned,F& body) {
    static_assert(std::is_aggregate_v<R> && std::is_trivially_copyable_v<R>);
    using Wire=ClosedTags<R>;
    std::optional<R> native;
    Wire before{};
    auto read=[&] {
        // Check arity and types at instantiation. Label lookup uses field names.
        auto& [kind,stage,target]=native.emplace(body());
        static_assert(std::is_same_v<decltype(kind),std::string_view> &&
                      std::is_same_v<decltype(stage),std::string_view> &&
                      std::is_same_v<decltype(target),std::uint32_t>);
        static_assert(std::is_same_v<decltype(R::kind),std::string_view> &&
                      std::is_same_v<decltype(R::stage),std::string_view> &&
                      std::is_same_v<decltype(R::target),std::uint32_t>);
        before={Wire::find(native->kind,native->stage,target),target};
        return before;
    };
    const auto out=::pal4::mods::v2::invoke<Wire>(id,{},nullptr,0,read);
    if(native && (!before.label || (out.label==before.label && out.target==before.target)))return *native;
    if(!out.label)return native ? *native : body();
    R result{};
    if(!out.label->kind.empty()){
        result.kind=out.label->kind;
        result.stage=out.label->stage;
        result.target=out.target;
    }
    return result;
}

// Complete output domain for ordinary effects. No particle slot, depth token,
// borrowed receiver, or caller memory is ever sent to the guest.
struct EffectStateValue {
    std::int32_t source=4,destination=5;
    bool blend=true,depthTest=true,depthWrite=false;
    std::int32_t cull=1;
    bool representable=true;

    bool valid() const noexcept {
        return representable && 0<=source && source<=9 && 0<=destination && destination<=9 &&
               1<=cull && cull<=3;
    }
    void pal4ReflectV2(Visitor& visitor) {
        if(!valid())throw std::invalid_argument("Unsupported native effect state");
        auto next=*this;
        std::string particle="none";
        visitor.field("source",::pal4::mods::v2::bind(next.source));
        visitor.field("destination",::pal4::mods::v2::bind(next.destination));
        visitor.field("blend",::pal4::mods::v2::bind(next.blend));
        visitor.field("depthTest",::pal4::mods::v2::bind(next.depthTest));
        visitor.field("depthWrite",::pal4::mods::v2::bind(next.depthWrite));
        visitor.field("cull",::pal4::mods::v2::bind(next.cull));
        visitor.field("particle",::pal4::mods::v2::bind(particle));
        if(!next.valid() || particle!="none")throw std::invalid_argument("Invalid effect state");
        *this=next;
    }
};

template<class R,class F>
R effect_state(std::uint64_t id,Slot,Slot*,unsigned,F& body) {
    static_assert(std::is_same_v<R,::pal4::portable::EffectRenderState>);
    using Blend=decltype(R::source);
    using Cull=decltype(R::cull);
    using Look=decltype(R::particle_look);
    static_assert(sizeof(R)==40 && std::is_aggregate_v<R> && std::is_trivially_copyable_v<R> &&
                  sizeof(Look)==24 && std::is_aggregate_v<Look>);
    static_assert(int(Blend::zero)==0 && int(Blend::one)==1 && int(Blend::source_color)==2 &&
                  int(Blend::inverse_source_color)==3 && int(Blend::source_alpha)==4 &&
                  int(Blend::inverse_source_alpha)==5 && int(Blend::destination_color)==6 &&
                  int(Blend::inverse_destination_color)==7 && int(Blend::destination_alpha)==8 &&
                  int(Blend::inverse_destination_alpha)==9 && int(Cull::none)==1 &&
                  int(Cull::clockwise)==2 && int(Cull::counter_clockwise)==3);
    constexpr auto plain=[](const Look& p) {
        const auto& [optimized,daylight,depth,nearClip,farClip,radius]=p;
        static_assert(std::is_same_v<decltype(depth),const std::uint32_t> &&
                      std::is_same_v<decltype(optimized),const bool>);
        return !optimized && daylight==1.f && depth==0 && nearClip==0.f && farClip==0.f &&
               radius==1200.f;
    };
    static_assert(plain(Look{}) && plain(R{}.particle_look));
    std::optional<R> native;
    auto read=[&] {
        auto& [src,dst,blend,test,write,cull,look]=native.emplace(body());
        static_assert(std::is_same_v<decltype(src),Blend> && std::is_same_v<decltype(dst),Blend> &&
                      std::is_same_v<decltype(blend),bool> && std::is_same_v<decltype(test),bool> &&
                      std::is_same_v<decltype(write),bool> && std::is_same_v<decltype(cull),Cull> &&
                      std::is_same_v<decltype(look),Look>);
        return EffectStateValue{int(native->source),int(native->destination),native->blend,
                                native->depth_test,native->depth_write,int(native->cull),plain(look)};
    };
    const auto out=::pal4::mods::v2::invoke<EffectStateValue>(id,{},nullptr,0,read);
    if(!out.valid())return native ? *native : body();
    // Retain the exact native look (including signed zeros) on reads/edits.
    // Direct replacement has an explicit "none" look, never an invented resource.
    R result=native.value_or(R{});
    result.source=static_cast<Blend>(out.source);
    result.destination=static_cast<Blend>(out.destination);
    result.blend=out.blend;
    result.depth_test=out.depthTest;
    result.depth_write=out.depthWrite;
    result.cull=static_cast<Cull>(out.cull);
    return result;
}

// Result-only RGBA8 projection. No input slots cross the wire: in particular,
// const float* color arrays have no proven length or independent lifetime.
template<class R,class F>
R rgba8(std::uint64_t id,Slot,Slot*,unsigned,F& body) {
    using Byte = std::uint8_t;
    using Channels = std::array<Byte,4>;
    static_assert(sizeof(R)==4 && std::is_trivially_copyable_v<R> &&
                  std::is_standard_layout_v<R> && std::is_aggregate_v<R> &&
                  std::is_same_v<decltype(R::red),Byte> &&
                  std::is_same_v<decltype(R::green),Byte> &&
                  std::is_same_v<decltype(R::blue),Byte> &&
                  std::is_same_v<decltype(R::alpha),Byte>);
    auto read=[&] {
        const auto color=body();
        return Channels{color.red,color.green,color.blue,color.alpha};
    };
    // The fixed-size sequence bridge rejects a malformed length or a non-u8
    // element and rolls the *whole* result back. Never narrow a guest integer.
    const auto c=::pal4::mods::v2::invoke<Channels>(id,{},nullptr,0,read);
    R out{};
    out.red=c[0];out.green=c[1];out.blue=c[2];out.alpha=c[3];
    return out;
}

// math projections are value-only. Never forward rw pointers, matrix flags,
// padding, the address of a component, or a native object's lifetime.
using Triple = std::array<float,3>;
using Affine = std::array<Triple,4>;

template<class T>
Triple coordinates(const T& value) noexcept {
    static_assert(sizeof(T)==12 && std::is_same_v<decltype(value.x),float> &&
                  std::is_same_v<decltype(value.y),float> && std::is_same_v<decltype(value.z),float>);
    return {value.x,value.y,value.z};
}

inline bool valid_coordinates(const Triple& v) noexcept {
    for(float x:v)if(!std::isfinite(x) || std::abs(x)>1.e6f)return false;
    return true;
}

inline bool same_coordinates(const Triple& a,const Triple& b) noexcept {
    for(unsigned i=0;i<3;++i)
        if(std::bit_cast<std::uint32_t>(a[i])!=std::bit_cast<std::uint32_t>(b[i]))return false;
    return true;
}

inline bool valid_affine(const Affine& value) noexcept {
    for(const auto& v:value)if(!valid_coordinates(v))return false;
    // Relative volume also rejects nearly parallel bases and extreme aspect
    // ratios. Permit nonuniform scales and reflections; never infer orthogonality.
    double m=0;
    for(unsigned i=0;i<3;++i)
        for(float x:value[i])if(std::abs(x)>m)m=std::abs(x);
    if(m<1.e-6)return false;
    const auto& a=value[0];const auto& b=value[1];const auto& c=value[2];
    const double determinant=
        a[0]*(double(b[1])*c[2]-double(b[2])*c[1])+
        a[1]*(double(b[2])*c[0]-double(b[0])*c[2])+
        a[2]*(double(b[0])*c[1]-double(b[1])*c[0]);
    return std::abs(determinant)>1.e-5*m*m*m;
}

template<class R,class F>
R vector3(std::uint64_t id,Slot owner,Slot* args,unsigned count,F& body) {
    owner.writable=false;inputs(args,count);
    std::optional<R> original;
    auto read=[&] {return coordinates(original.emplace(body()));};
    const auto v=::pal4::mods::v2::invoke<Triple>(id,owner,args,count,read);
    if(original && same_coordinates(v,coordinates(*original)))return *original;
    if(!valid_coordinates(v))return original?*original:body();
    R out{};
    out.x=v[0];out.y=v[1];out.z=v[2];
    return out;
}

template<class R,class F>
R affine3(std::uint64_t id,Slot owner,Slot* args,unsigned count,F& body) {
    static_assert(sizeof(R)==64 && std::is_integral_v<decltype(R::flags)> && sizeof(decltype(R::flags))==4);
    owner.writable=false;inputs(args,count);
    std::optional<R> original;
    Affine before{};
    auto read=[&]() -> Affine {
        const auto& m=original.emplace(body());
        before={coordinates(m.right),coordinates(m.up),coordinates(m.at),coordinates(m.pos)};
        return before;
    };
    const auto v=::pal4::mods::v2::invoke<Affine>(id,owner,args,count,read);
    if(original && same_coordinates(v[0],before[0]) && same_coordinates(v[1],before[1]) &&
       same_coordinates(v[2],before[2]) && same_coordinates(v[3],before[3]))return *original;
    if(!valid_affine(v))return original?*original:body();
    R out{};
    auto assign=[](auto& dest,const Triple& row){dest.x=row[0];dest.y=row[1];dest.z=row[2];};
    assign(out.right,v[0]);assign(out.up,v[1]);assign(out.at,v[2]);assign(out.pos,v[3]);
    out.flags=0; // general transform, no stale identity/orthonormal shortcuts
    return out;
}

template<class R, class F, class Bound>
R appearance(std::uint64_t id, Slot owner, Slot* args, unsigned count, F& body, Bound bound) {
    using Wire = std::vector<Appearance<typename R::value_type>>;
    std::optional<R> original;
    auto read = [&] {
        original.emplace(body());
        Wire value;
        if (original->size() > 4096) return value;
        value.reserve(original->size());
        for (const auto& item : *original) value.push_back({item});
        return value;
    };
    inputs(args, count);
    owner.writable = false;
    auto value = ::pal4::mods::v2::invoke<Wire>(id, owner, args, count, read);
    const auto draws = original ? original->size() : bound();
    bool ok = value.size() == draws;
    for (const auto& row : value) ok = ok && row.valid();
    if (!ok) return original ? std::move(*original) : body();
    R out;
    out.reserve(draws);
    for (auto& row : value) out.push_back(std::move(row.item));
    return out;
}

template<class R, class F, class Point>
R floor_query(std::uint64_t id, Slot owner, Slot* args, unsigned count, F& body,
              std::size_t triangles, const Point& position, float above, float below, bool from_top) {
    // Invalid input must follow the original validation/exception path.
    for (float x : position) if (!std::isfinite(x)) return body();
    if (!std::isfinite(above) || !std::isfinite(below) || above < 0 || below < 0 ||
        (from_top && (!std::isfinite(position[1]+above) || !std::isfinite(position[1]-below) ||
                      (above == 0 && below == 0)))) return body();
    using Wire = std::optional<Floor<typename R::value_type>>;
    std::optional<R> original;
    auto read = [&]() -> Wire {
        original.emplace(body());
        if (!*original) return {};
        return Floor<typename R::value_type>{**original};
    };
    inputs(args, count);
    if (count) args[0] = {}; // Native triangle storage is not an input handle.
    owner.writable = false;
    auto value = ::pal4::mods::v2::invoke<Wire>(id, owner, args, count, read);
    if (!value) return {};
    const auto& item = value->item;
    bool ok = item.triangle < triangles;
    for (float x : item.position) ok = ok && std::isfinite(x);
    const float dy = item.position[1] - position[1];
    if (!ok || dy > above || -dy > below) return original ? std::move(*original) : body();
    return item;
}
} // namespace pal4::mods::v2::values
