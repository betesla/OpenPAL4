#include "core/base/async_diagnostics.h"
#include <fstream>
#include <utility>

namespace pal4::portable {
AsyncDiagnostics::AsyncDiagnostics(){
    try{worker_=std::thread([this]{Run();});}catch(const std::exception&){}
}
AsyncDiagnostics::~AsyncDiagnostics(){
    {std::lock_guard lock(mutex_);stopping_=true;}
    ready_.notify_one();if(worker_.joinable())worker_.join();
}
bool AsyncDiagnostics::Submit(std::string directory,std::string status,std::string performance){
    if(!Ready())return false;
    {std::lock_guard lock(mutex_);
        if(stopping_)return false;
        pending_=Sample{std::move(directory),std::move(status),std::move(performance)};
    }
    ready_.notify_one();return true;
}
void AsyncDiagnostics::Run(){
    for(;;){
        Sample sample;
        {
            std::unique_lock lock(mutex_);
            ready_.wait(lock,[this]{return stopping_ || pending_.has_value();});
            if(!pending_)return;
            sample=std::move(*pending_);pending_.reset();
        }
        try{
            const auto write=[&](const char* name,const std::string& text){
                std::ofstream out(sample.directory+'/'+name,std::ios::binary|std::ios::trunc);
                out.write(text.data(),static_cast<std::streamsize>(text.size()));out.close();
                if(!out)++failures_;
            };
            write("status.json",sample.status);write("performance.json",sample.performance);
        }catch(const std::exception&){++failures_;}
    }
}
}
