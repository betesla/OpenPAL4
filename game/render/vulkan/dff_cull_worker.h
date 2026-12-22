#pragma once
#include "dff_cull_batch.h"
#ifdef __SWITCH__
#include <switch.h>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace pal4::vulkan {
// No RW objects or pointers leave the caller. A failed startup or affinity
// request makes Submit return false, leaving the caller's serial path intact.
class DffCullWorker {
    std::mutex mutex_;std::condition_variable condition_;std::thread thread_;
    const std::vector<DffCullBatchItem>* items_{};std::optional<DffValidatedFrustum> frustum_;
    std::vector<DffCullBatchResult> result_;std::exception_ptr error_;
    bool ready_{},usable_{},pending_{},done_{},stop_{};
public:
    DffCullWorker() noexcept {
        try {
            u64 allowed=0,mainMask=0;s32 preferred=0;
            if(R_FAILED(svcGetInfo(&allowed,InfoType_CoreMask,CUR_PROCESS_HANDLE,0)) ||
               R_FAILED(svcGetThreadCoreMask(&preferred,&mainMask,CUR_THREAD_HANDLE)))return;
            const auto available=allowed & ~mainMask & 0xffffffffull;if(!available)return;
            unsigned core=0;while((available & (1ull<<core))==0)++core;
            thread_=std::thread([this,core]{
                const bool ok=R_SUCCEEDED(svcSetThreadCoreMask(CUR_THREAD_HANDLE,static_cast<s32>(core),1u<<core));
                std::unique_lock lock(mutex_);usable_=ok;ready_=true;condition_.notify_all();if(!ok)return;
                for(;;){condition_.wait(lock,[this]{return pending_||stop_;});if(stop_)return;
                    lock.unlock();std::vector<DffCullBatchResult> result;std::exception_ptr error;
                    try{result=ComputeDffCullBatch(*items_,*frustum_);}catch(...){error=std::current_exception();}
                    lock.lock();result_=std::move(result);error_=error;pending_=false;done_=true;condition_.notify_all();}
            });
            std::unique_lock lock(mutex_);condition_.wait(lock,[this]{return ready_;});
        }catch(...){usable_=false;}
    }
    ~DffCullWorker(){if(thread_.joinable()){{std::lock_guard lock(mutex_);stop_=true;condition_.notify_all();}thread_.join();}}
    bool Submit(const std::vector<DffCullBatchItem>& items,DffValidatedFrustum frustum){
        std::lock_guard lock(mutex_);if(!usable_||pending_)return false;
        items_=&items;frustum_=std::move(frustum);error_={};done_=false;pending_=true;condition_.notify_one();return true;
    }
    std::vector<DffCullBatchResult> Wait(){std::unique_lock lock(mutex_);condition_.wait(lock,[this]{return done_;});if(error_)std::rethrow_exception(error_);return std::move(result_);}
};
}
#endif

#ifndef __SWITCH__
#include "core/base/frame_worker.h"
#include <optional>
#include <utility>
namespace pal4::vulkan {
class DffCullWorker {
    portable::FrameWorker worker_{"PAL4-Cull"};
    std::vector<DffCullBatchResult> result_;
public:
    ~DffCullWorker() { try { worker_.Wait(); } catch (...) {} }
    bool Submit(const std::vector<DffCullBatchItem>& items, DffValidatedFrustum frustum) {
        return worker_.Submit([this, &items, frustum = std::move(frustum)] {
            result_ = ComputeDffCullBatch(items, frustum);
        });
    }
    std::vector<DffCullBatchResult> Wait() {
        worker_.Wait();
        return std::move(result_);
    }
};
}
#endif
