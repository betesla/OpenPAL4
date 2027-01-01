#include "core/mods/scene_surface.h"
#include <RmlUi/Core.h>
#include <algorithm>

namespace pal4::sdl_game {
// Rml owns the GPU buffers; one transient mesh, no persistent texture or
// graphics state, and no callbacks into an author script during rendering.
void DrawSceneFx(Rml::Context& context){
    const auto& strokes=mods::surface::frame.strokes;
    if(strokes.empty())return;
    const auto dim=context.GetDimensions();
    if(dim.x<=0 || dim.y<=0)return;
    Rml::Mesh mesh;
    for(const auto& s:strokes){
        const auto a=s.rgba&255u;
        const auto channel=[&](unsigned shift){return static_cast<unsigned char>(((s.rgba>>shift)&255u)*a/255u);};
        const Rml::ColourbPremultiplied rgba(channel(24),channel(16),channel(8),static_cast<unsigned char>(a));
        const float x=s.a.x*dim.x,y=s.a.y*dim.y,u=s.b.x*dim.x,v=s.b.y*dim.y;
        const float r=std::max(.5f,s.width*dim.y/1200.f);
        const float len=std::hypot(u-x,v-y);
        const float dx=len>0?(u-x)*r/len:r,dy=len>0?(v-y)*r/len:0;
        const auto base=static_cast<int>(mesh.vertices.size());
        for(auto p:std::array<Rml::Vector2f,4>{{{x-dx+dy,y-dy-dx},{u+dx+dy,v+dy-dx},
                                                {u+dx-dy,v+dy+dx},{x-dx-dy,y-dy+dx}}}){
            auto& vertex=mesh.vertices.emplace_back();
            vertex.position=p;vertex.colour=rgba;vertex.tex_coord={0.f,0.f};
        }
        for(int i:{0,1,2,0,2,3})mesh.indices.push_back(base+i);
    }
    auto& manager=context.GetRenderManager();
    manager.PrepareRender(dim);
    struct Reset{Rml::RenderManager& manager;~Reset(){manager.ResetState();}} reset{manager};
    auto geometry=manager.MakeGeometry(std::move(mesh));
    geometry.Render({});
    mods::surface::frame.submitted=strokes.size();
}
}
