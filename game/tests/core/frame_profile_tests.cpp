#include "core/base/frame_profile.h"
#include "core/effects/render_profile_detail.h"
#include <cstdlib>
#include <iostream>
#include <thread>
using namespace pal4::portable::profile;
void Require(bool passed){if(!passed){std::cerr<<"profile contract failed\n";std::exit(1);}}
int main(){
    Require(recorder.Request("FRAME 0 0").find("unavailable")!=std::string::npos);
    {
        FrameScope frame;Scope parent("parent");Context("Q01",800,600,0);
        {Scope child("child");Draw(9);Upload(42);Shader();Package(17);}
        Require(current.events[1].depth==1);
        Require(current.events[1].duration_ms>=0);
        for(int i=0;i<530;++i){Scope excess("bounded");}
    }
    auto reply=recorder.Request("FRAME 1 0");
    Require(reply.find("\"draws\":1")!=std::string::npos);
    Require(reply.find("\"triangles\":3")!=std::string::npos);
    Require(reply.find("\"event_count\":512")!=std::string::npos);
    Require(reply.find("\"dropped_events\":20")!=std::string::npos);
    Require(reply.find("\"next\":16")!=std::string::npos);
    Require(reply.find("\"width\":800")!=std::string::npos);
    Require(recorder.Request("DRAWS 1 0").find("\"vertices\":9")!=std::string::npos);
    Require(recorder.Request("DRAWS 1 2").find("invalid offset")!=std::string::npos);
    Require(recorder.Request("FRAME 1 9999").find("invalid offset")!=std::string::npos);
    Require(recorder.Request("FRAME 1 512").find("\"next\":-1")!=std::string::npos);
    recorder.Gpu(1,3.5);
    Require(recorder.Request("FRAME 1 0").find("\"gpu_ms\":3.5")!=std::string::npos);
    {FrameScope frame;for(unsigned i=0;i<1050;++i)Draw(6);}
    Require(recorder.Request("FRAME 2 0").find("\"draws\":1050")!=std::string::npos);
    Require(recorder.Request("FRAME 2 0").find("\"draw_records_dropped\":26")!=std::string::npos);
    recorder.Request("STOP");{FrameScope frame;Require(!active);}
    recorder.Request("START");
    std::thread reader([]{for(int i=0;i<500;++i)Require(recorder.Request("STATUS").find("\"schema\":1")!=std::string::npos);});
    for(unsigned i=0;i<Recorder::capacity+1;++i){FrameScope frame;Scope event("wrap");}
    reader.join();
    Require(recorder.Request("FRAME 1 0").find("expired")!=std::string::npos);
    Require(recorder.Request("RENDER_DETAIL ON garbage").find("error")!=std::string::npos);
    Require(!render_detail_enabled.load());
    {
        FrameScope frame;
        {RenderDetailScope disabled(RenderDetail::cull);}
        Require(current.count==0);
        Require(recorder.Request("RENDER_DETAIL ON")=="{\"ok\":true}");
        for(int i=0;i<2000;++i)AddRenderDetail(RenderDetail::cull,current.start_ms,0.25);
        Require(current.count==1&&current.dropped==0);
        Require(current.events[0].duration_ms==500.0);
        {RenderDetailScope enabled(RenderDetail::material);}
        Require(current.count==2&&current.events[1].duration_ms>=0);
    }
    {
        FrameScope frame;
        AddRenderDetail(RenderDetail::cull,current.start_ms,1.0);
        Require(current.count==1&&current.events[0].duration_ms==1.0);
        for(unsigned i=1;i<512;++i){Scope fill("fill");}
        AddRenderDetail(RenderDetail::draw,current.start_ms,1.0);
        Require(current.count==512&&current.dropped==1);
    }
    recorder.Request("RENDER_DETAIL OFF");
    Require(recorder.Request("STATUS").find("\"in_progress\":0")!=std::string::npos);
    std::cout<<"profile ring, nesting, pagination, GPU association, bounds and concurrent reads passed\n";
}
