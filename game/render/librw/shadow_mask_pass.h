#pragma once
#include <functional>
namespace rw {struct Camera;}
namespace pal4::graphics {
void RenderLibrwShadowMask(rw::Camera&,const std::function<void()>& begin,
                         const std::function<void()>& end,const std::function<void()>& drawActor);
}
