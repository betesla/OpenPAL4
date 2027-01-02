#pragma once
#include "atomic_mesh.h"
#include <algorithm>
#include <array>
#include <memory>
#include <span>

namespace pal4::vulkan {
// Immutable bind vertices/indices only. Every submission still supplies
// live palette rows, clipping, appearance, transform and batch boundaries.
// Identity is assigned when the native bind template is built, not derived
// from a pointer that can be recycled after an actor or level change.
class SkinRangeCache {
    struct Part {
        std::uint64_t id;
        std::size_t rows;
        bool operator==(const Part&) const = default;
    };
    struct Entry {
        std::vector<AtomicVertex> vertices;
        std::vector<std::uint32_t> indices;
        std::vector<Part> parts;
        std::shared_ptr<void> lease;
        std::uint64_t last{};
        std::size_t Bytes() const {
            return vertices.capacity()*sizeof(AtomicVertex)+indices.capacity()*sizeof(std::uint32_t)
                +parts.capacity()*sizeof(Part);
        }
    };
    static constexpr std::size_t limit=16*1024*1024;
    static constexpr std::size_t ways=8, sets=64;
    std::vector<Entry> entries_=std::vector<Entry>(ways*sets);
    std::size_t bytes_{},used_{},vertices_{},indices_{};
    std::uint64_t clock_{};
    Entry* current_{};
    bool miss_{};
    void Truncate(AtomicMesh& mesh){
        auto& e=*current_;
        e.lease.reset();
        e.parts.resize(used_);
        mesh.vertices.resize(vertices_);
        mesh.indices.resize(indices_);
        miss_=true;
    }
public:
    bool Active()const noexcept{return current_!=nullptr;}
    std::size_t Vertices(const AtomicMesh& mesh)const{return current_?vertices_:mesh.vertices.size();}
    std::size_t Indices(const AtomicMesh& mesh)const{return current_?indices_:mesh.indices.size();}
    void Begin(AtomicMesh& mesh,std::uint64_t id){
        // A busy street can emit over 100 distinct transform runs per frame.
        // Bound both lookup cost and residency across successive camera turns.
        const auto set=(id*11400714819323198485ull)>>58;
        auto* begin=entries_.data()+ways*set;
        for(auto& e:std::span<Entry>(begin,ways))
            if(!e.parts.empty() && e.parts.front().id==id){current_=&e;break;}
        if(!current_){
            current_=std::min_element(begin,begin+ways,[](const auto& a,const auto& b){return a.last<b.last;});
            current_->parts.clear();
            current_->lease.reset();
            current_->vertices.clear();
            current_->indices.clear();
        }
        auto& e=*current_;
        bytes_-=e.Bytes();
        e.last=++clock_;
        mesh.vertices.swap(e.vertices);
        mesh.indices.swap(e.indices);
        vertices_=indices_=used_=0;
        miss_=false;
    }
    bool Match(AtomicMesh& mesh,std::uint64_t id,std::size_t rows,const AtomicMesh& part){
        auto& e=*current_;
        const Part key{id,rows};
        const bool same=used_<e.parts.size() && e.parts[used_]==key;
        if(!same){
            if(!miss_)Truncate(mesh);
            e.parts.push_back(key);
        }
        ++used_;
        vertices_+=part.vertices.size();
        indices_+=part.indices.size();
        return same;
    }
    std::shared_ptr<void> Finish(AtomicMesh& mesh){
        if(!current_)return {};
        auto& e=*current_;
        if(used_!=e.parts.size())Truncate(mesh);
        // Do not populate GPU pages for one-off or still changing ranges.
        if(!miss_ && vertices_>=256 && !e.lease)e.lease=std::make_shared<char>();
        return e.lease;
    }
    void Release(AtomicMesh& mesh,bool complete) noexcept {
        if(!current_)return;
        auto& e=*current_;
        mesh.vertices.swap(e.vertices);
        mesh.indices.swap(e.indices);
        if(!complete || e.Bytes()>limit)e={};
        bytes_+=e.Bytes();
        current_=nullptr;
        while(bytes_>limit){
            Entry* victim=nullptr;
            for(auto& v:entries_)if(v.last && (!victim || v.last<victim->last))victim=&v;
            bytes_-=victim->Bytes();
            *victim={};
        }
    }
};
} // namespace pal4::vulkan
