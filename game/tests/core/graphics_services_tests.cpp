#include "core/session/game_session.h"
#include "core/session/graphics_services.h"
#include <iostream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool ok){if(!ok)throw std::runtime_error("chapter graphics service ownership contract");}
template<class F>void Reject(F f){bool rejected=false;try{f();}catch(const std::logic_error&){rejected=true;}Check(rejected);}
class LifetimeProbe final:public ChapterGraphicsServices {
    TextCatalog& borrowed_;bool& abandoned_;bool& destroyed_;
    [[noreturn]] static void NotGpu(){throw std::logic_error("CPU lifetime probe cannot provide graphics");}
public:
    LifetimeProbe(TextCatalog& c,bool& a,bool& d):borrowed_(c),abandoned_(a),destroyed_(d){}
    ~LifetimeProbe(){destroyed_=true;}
    void Abandon() noexcept override {abandoned_=borrowed_.contains(1);}
    void ApplySceneLighting(const RenderCamera&,int,int)override{NotGpu();}
    void UploadWorld(const Scene&)override{NotGpu();}
    void UploadPlayer(const Scene&)override{NotGpu();}
    void ReleasePlayer()override{NotGpu();}
    void ReleasePlayback()override{NotGpu();}
    void ReleaseSequence()override{NotGpu();}
    void ReleaseEnvironmentGraphics(ChapterHost&)override{NotGpu();}
    void UploadEnvironmentGraphics(ChapterHost&)override{NotGpu();}
    void DrawEnvironmentGraphics(ChapterHost&,const Matrix&,bool)override{NotGpu();}
    void ReleaseNpcGraphics(ChapterHost&)override{NotGpu();}
    void UploadNpcGraphics(ChapterHost&)override{NotGpu();}
    void ReleaseObjectGraphics(ChapterHost&)override{NotGpu();}
    void UploadObjectGraphics(ChapterHost&)override{NotGpu();}
};
}
int main()try{
    bool abandoned=false,destroyed=false;
    {
        ChapterHost host;Check(!host.Graphics());
        host.environment_draws=host.environment_triangles=host.sky_triangles=5;
        host.npc_draws=host.npc_triangles=host.object_draws=host.object_triangles=5;
        ReleaseEnvironmentGraphics(host);ReleaseNpcGraphics(host);ReleaseObjectGraphics(host);
        ReleaseChapterPlayerGraphics(host);ReleaseChapterPlaybackGraphics(host);ReleaseChapterSequenceGraphics(host);
        Check(!host.Graphics() && !host.environment_draws && !host.environment_triangles && !host.sky_triangles &&
            !host.npc_draws && !host.npc_triangles && !host.object_draws && !host.object_triangles);
        Reject([&]{UploadChapterWorldGraphics(host,{});});
        Reject([&]{UploadChapterPlayerGraphics(host,{});});
        Reject([&]{host.BindGraphics(nullptr);});Check(!host.Graphics());
        host.item_messages.emplace(1,"borrowed chapter dependency");
        host.BindGraphics(std::make_unique<LifetimeProbe>(host.item_messages,abandoned,destroyed));
        auto* owner=host.Graphics();Check(owner);
        Reject([&]{UploadChapterWorldGraphics(host,{});});
        bool rejectedOwnerAbandoned=false,rejectedOwnerDestroyed=false;
        Reject([&]{host.BindGraphics(std::make_unique<LifetimeProbe>(host.item_messages,rejectedOwnerAbandoned,rejectedOwnerDestroyed));});
        Check(host.Graphics()==owner && !abandoned && !destroyed && rejectedOwnerDestroyed && !rejectedOwnerAbandoned);
    }
    Check(abandoned && destroyed);
    std::cout<<"CPU-only chapter, absent-resource retirement, required uploads and one owned graphics service passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
