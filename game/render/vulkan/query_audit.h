#pragma once
#include "render/vulkan/directional_frame.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>

namespace pal4::vulkan::queryaudit {
using Word=std::uint32_t;
using Vec=std::array<float,3>;
inline constexpr Word limit=512, width=limit+2;
struct Item {
    Word first{},count{},atomic{};
    std::uint64_t asset{};
    Vec low{},high{};
};
struct Mapping {
    AuditFrameKey key{};
    const char* fault{};
    Word actors{},objects{},count{},masked{},dropped{};
    std::array<Item,limit> item{};
};
// Aliases the unused raster area starting at 784. Only explicit query
// captures extend the descriptor past its ordinary 6928 bytes. Contiguous
// partition: (exclusive end << 1) | known. End 65536 must not wrap at 16 bits.
inline constexpr Word staticBin=limit,unknownBin=limit+1;
struct Gpu {
    Word active{},count{},overflow{},pad{};
    std::array<Word,limit> ranges{};
    // primary, indirect, visibility, secondary point; see auditPrimitive.
    std::array<Word,4*width> bins{};
};
static_assert(sizeof(Gpu)==10288 && offsetof(Gpu,ranges)==16 && offsetof(Gpu,bins)==2064);
inline constexpr std::size_t captureBytes=784+sizeof(Gpu);
static_assert(captureBytes==11072);
inline bool complete(const Mapping& m)noexcept{
    if(m.count>limit || std::uint64_t(m.actors)+m.objects>65536)return false;
    Word first=0;
    for(Word i=0;i<m.count;++i){
        const auto& s=m.item[i];
        if(!s.count || s.first!=first || s.count>65536-first ||
           (first<m.actors && s.count>m.actors-first))return false;
        first+=s.count;
    }
    return first==m.actors+m.objects;
}
inline Gpu upload(const Mapping& map)noexcept{
    Gpu g{};g.active=1;
    if(!map.fault && complete(map)){
        g.count=map.count;
        for(Word i=0;i<map.count;++i){
            const auto& s=map.item[i];
            g.ranges[i]=((s.first+s.count)<<1)|Word(s.asset!=0);
        }
    }
    return g;
}
inline const char* verify(const Mapping& m,const Gpu& g,const std::array<Word,4>& hits)noexcept{
    if(m.fault)return m.fault;
    if(!complete(m))return "bad-partition";
    if(g.active!=1 || g.count!=m.count || g.pad || g.ranges!=upload(m).ranges)return "range-drift";
    if(g.overflow)return "counter-overflow";
    for(Word lane=0;lane<4;++lane){
        std::uint64_t total=0;
        for(Word i=0;i<width;++i){
            const Word n=g.bins[lane*width+i];
            if(i<limit && n && (i>=m.count || !m.item[i].asset))return "invalid-bin";
            total+=n;
        }
        if(total!=hits[lane])return "hit-mismatch";
    }
    return nullptr;
}

struct Collection {
    // Buffered object runs may subsequently be clipped or discarded.
    // Only accepted primitives in the final BLAS consume the joint quota.
    struct Group {std::array<Item,limit> items{};Word count{},total{};};
    Mapping map{};
    Group actors,objects;
    const void* list{};
    bool sealed{};
    std::size_t hashRemaining=128u<<20;
    // A draw-local ActorDffSource is immutable. Count each distinct live
    // source once per capture; an expired identity cannot match reused memory.
    // No merging: even adjacent instances of the same asset keep distinct bins.
    struct Memo {
        std::weak_ptr<const void> owner;
        const void* bytes{};
        std::size_t size{};
        std::uint64_t hash{};
    };
    std::array<Memo,limit> cache{};
    Word cached{};
    void reject(const char* why)noexcept{if(!map.fault)map.fault=why;}
    void append(const void* source,bool skin,std::size_t begin,std::size_t end,
                std::span<const std::uint8_t> dff,std::size_t atomic)noexcept{
        appendOwned(source,skin,begin,end,dff,atomic,{});
    }
    void appendOwned(const void* source,bool skin,std::size_t begin,std::size_t end,
                std::span<const std::uint8_t> dff,std::size_t atomic,
                const std::shared_ptr<const void>& lifetime)noexcept{
        if(begin==end)return;
        if(!source || sealed || (list && list!=source))return reject("other-list");
        list=source;
        auto& group=skin?actors:objects;
        if(begin%3 || end%3 || end<begin || begin/3!=group.total || end/3>UINT32_MAX)
            return reject("range-gap");
        group.total=Word(end/3);
        if(group.count==limit)return;
        auto& item=group.items[group.count++];
        item.first=Word(begin/3);item.count=Word((end-begin)/3);
        if(dff.empty() || atomic>UINT32_MAX)return;
        if(lifetime)for(Word i=0;i<cached;++i){
            const auto& c=cache[i];
            if(c.bytes==dff.data() && c.size==dff.size() && c.owner.lock()==lifetime){
                item.asset=c.hash;item.atomic=Word(atomic);
                return;
            }
        }
        if(dff.size()>hashRemaining)return reject("hash-budget");
        hashRemaining-=dff.size();
        std::uint64_t hash=14695981039346656037ull;
        for(auto c:dff){hash^=c;hash*=1099511628211ull;}
        if(lifetime && cached<limit)cache[cached++]={lifetime,dff.data(),dff.size(),hash};
        item.asset=hash;item.atomic=Word(atomic);
    }
    void finish(const void* source,std::span<const Vec> posed,Word prefix,Word tail,Word masked,Word dropped)noexcept{
        if(sealed || (list && list!=source))return reject("other-list");
        sealed=true;map.actors=prefix;map.objects=tail;map.masked=masked;map.dropped=dropped;
        if(prefix!=actors.total || tail>objects.total || posed.size()%3 ||
           posed.size()/3!=std::uint64_t(prefix)+tail || posed.size()/3>65536)
            return reject("final-size");
        auto add=[&](const Group& group,Word base,Word n){
            Word cursor=0;
            for(Word i=0;i<group.count && cursor<n;++i){
                if(map.count>=limit || group.items[i].first!=cursor)break;
                auto& item=map.item[map.count++];
                item=group.items[i];
                item.first+=base;item.count=std::min(item.count,n-cursor);
                cursor+=item.count;
                auto vertices=posed.subspan(std::size_t(item.first)*3,std::size_t(item.count)*3);
                item.low=item.high=vertices.front();
                for(const auto& v:vertices)for(unsigned j=0;j<3;++j){
                    item.low[j]=std::min(item.low[j],v[j]);item.high[j]=std::max(item.high[j],v[j]);
                }
            }
            if(cursor!=n)reject("range-limit");
        };
        add(actors,0,prefix);add(objects,prefix,tail);
    }
};

// Submission-thread scratch only. Readbacks take their own immutable snapshots
// before queue submission; never read a global "last frame" at fence retirement.
inline thread_local std::unique_ptr<Collection> capture;
inline void begin(bool enabled)noexcept{
    capture.reset(enabled?new(std::nothrow) Collection{}:nullptr);
    if(capture)capture->map.key=auditFrameKey;
}
inline void publish(DirectionalFrame& frame)noexcept{
    if(capture && !capture->sealed && capture->list)capture->reject("no-motion-build");
    auto send=[](const std::shared_ptr<DirectionalReadback>& slot){
        if(slot && slot->queryCapture)slot->queryCapture(*slot,capture?&capture->map:nullptr);
    };
    send(frame.report);
    if(frame.bounce!=frame.report)send(frame.bounce);
}
}
