#include <GLES3/gl3.h>
#include "librw_backend.h"
#include "render/librw/librw_render_backend.h"
#include "render/librw/librw_cg.h"
#include "core/session/game_session.h"

namespace pal4::sdl_game {
void BindLibrwChapterHost(portable::ChapterHost& host,portable::RenderBackend& backend) {
    auto renderer=std::make_unique<portable::ChapterSceneRenderer>(backend);
    std::function<void(int,int)> target=[&backend](int width,int height){
        GLint framebuffer{};glGetIntegerv(GL_FRAMEBUFFER_BINDING,&framebuffer);
        std::string error;
        if(!graphics::SetLibrwFramebuffer(backend,static_cast<std::uint32_t>(framebuffer),width,height,error))
            throw std::runtime_error("librw chapter target: "+error);
    };
    if(host.scene_cg)throw std::logic_error("chapter CG creating owner is already bound");
    host.scene_cg=graphics::CreateLibrwChapterCg([&host]{return std::filesystem::path(host.game_data);});
    host.scene_renderer=std::move(renderer);host.prepare_scene_target=std::move(target);
}
}
