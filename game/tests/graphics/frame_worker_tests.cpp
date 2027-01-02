#include "core/base/frame_worker.h"
#include <atomic>
#include <stdexcept>
#include <string_view>

int main(){
    using pal4::portable::FrameWorker;
    static std::thread::id startupThread;
    static unsigned startups;
    FrameWorker::SetThreadStartup([](const char* name) noexcept {
        if(std::string_view(name)=="PAL4-Frame"){
            startupThread=std::this_thread::get_id();
            ++startups;
        }
    });
    int result=0;
    {
        FrameWorker worker;
        worker.Wait();
        if(worker.Submit({}))return 1;
        std::thread::id other;
        const auto submit=[&]{other=std::this_thread::get_id();result=1;};
        if(!FrameWorker::Enabled())return (worker.Submit(submit) || startups)?2:0;
        if(!worker.Submit(submit) || worker.Submit(submit))return 3;
        worker.Wait();
        if(other==std::this_thread::get_id() || result!=1 || startupThread!=other)return 4;
        if(!worker.Submit([]{throw std::runtime_error("batch");}))return 5;
        try{worker.Wait();return 6;}catch(const std::runtime_error&){}
        worker.Wait();
        for(int i=1;i<=128;++i){
            if(!worker.Submit([&,i]{result=other==std::this_thread::get_id()?i:0;}))return 7;
            worker.Wait();
            if(result!=i)return 8;
        }
        if(!worker.Submit([&]{result=129;}))return 9;
    }
    if(result!=129 || startups!=1)return 10;
    // A loader can keep the producer and its TLS alive across game sessions.
    // Each session must still join pending work and allow a fresh start.
    static thread_local FrameWorker cached{"cached"};
    std::atomic<unsigned> completed{};
    for(unsigned i=1;i<=3;++i){
        FrameWorker retained{"retained"};
        {
            FrameWorker::Session run;
            {
                FrameWorker shortLived{"short"};
                if(!cached.Submit([&]{++completed;}) ||
                   !shortLived.Submit([&]{++completed;}) ||
                   !retained.Submit([&]{++completed;}))return 11;
            }
            FrameWorker nested{"nested"};
            {
                FrameWorker::Session inner;
                if(!nested.Submit([&]{++completed;}))return 12;
            }
            if(!nested.Submit([&]{++completed;}))return 13;
        }
        if(completed!=i*5)return 14;
    }
    return 0;
}
