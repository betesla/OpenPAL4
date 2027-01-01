#pragma once
#include <array>
#include <cstddef>
#include <span>
#include <memory>
namespace pal4::portable {struct ActorDffSource;}
namespace pal4::portable::actorfx {
// Draw-local identity. Source is immutable and alive until the scope exits.
struct Context {std::shared_ptr<const ActorDffSource> source;const void* instance{};std::size_t atomic{};};
inline thread_local const Context* current{};
struct Scope {const Context* prior;Context value;
 Scope(std::shared_ptr<const ActorDffSource> s,const void* i,std::size_t a):prior(current),value{std::move(s),i,a}{current=&value;}
 ~Scope(){current=prior;} Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
using Want = bool(*)(const Context&) noexcept;
inline thread_local Want want{};
using Apply = bool(*)(const Context&,const char*,std::span<const std::array<float,4>>,
                     std::span<std::array<float,3>>) noexcept;
inline thread_local Apply apply{};
// Optional exact prefilter: false only when Apply cannot match the topology.
// Never controls whether a mesh gets posed or submitted.
using Candidate = bool(*)(const Context&,const char*,std::size_t) noexcept;
inline thread_local Candidate candidate{};
}
