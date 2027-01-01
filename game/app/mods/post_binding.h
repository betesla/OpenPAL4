#pragma once
#include "core/mods/post_reload.h"
#include "render/vulkan/mods/post_graph.h"
#include <cstdio>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace pal4::mods {
inline PostBindingV1 PostCompiler() noexcept {
    using Request=vkmods::detail::PostRequest;
    static_assert(std::is_nothrow_move_assignable_v<Request>);
    return {
        [](const PostInputV1* input,std::size_t count,char* error,std::size_t capacity) noexcept -> void* {
            try {
                if(!count || count>16)throw std::invalid_argument("render.post.pass-count");
                std::vector<vkmods::PostSource> sources;
                for(std::size_t i=0;i<count;++i){
                    const auto& pass=input[i];
                    if(pass.size>16384)throw std::invalid_argument("render.post.source-size");
                    sources.push_back({pass.key,pass.owner,std::string(pass.data,pass.size)});
                }
                auto graph=vkmods::CompilePostGraph(std::move(sources));
                return new Request(vkmods::detail::PreparePostRequest(std::move(graph)));
            }catch(const std::exception& e){
                std::snprintf(error,capacity,"%s",e.what());
            }catch(...){
                std::snprintf(error,capacity,"render.post.internal");
            }
            return nullptr;
        },
        [](void* ticket,bool publish) noexcept {
            std::unique_ptr<Request> candidate(static_cast<Request*>(ticket));
            if(publish)vkmods::detail::CurrentPostRequest()=std::move(*candidate);
        }
    };
}
} // namespace pal4::mods
