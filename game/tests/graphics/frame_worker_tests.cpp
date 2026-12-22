#include "core/base/frame_worker.h"
#include <stdexcept>

int main(){
    using pal4::portable::FrameWorker;
    int result=0;
    {
        FrameWorker worker;
        worker.Wait();
        if(worker.Submit({}))return 1;
        std::thread::id other;
        const auto submit=[&]{other=std::this_thread::get_id();result=1;};
        if(!FrameWorker::Enabled())return worker.Submit(submit)?2:0;
        if(!worker.Submit(submit) || worker.Submit(submit))return 3;
        worker.Wait();
        if(other==std::this_thread::get_id() || result!=1)return 4;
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
    return result==129?0:10;
}
