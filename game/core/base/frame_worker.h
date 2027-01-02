#pragma once
#include <condition_variable>
#include <cstdlib>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#if defined(__ANDROID__) || defined(__linux__) || defined(__APPLE__)
#include <pthread.h>
#endif

namespace pal4::portable {
// One producer, one persistent worker, at most one outstanding batch. The
// producer owns all frame data and must Wait before reusing or releasing it.
// No work stealing: a graphics command buffer always has one exclusive writer.
class FrameWorker final {
    using ThreadStartup = void (*)(const char *) noexcept;
    inline static ThreadStartup startup_{};
    // Optional session for loaders which can unmap a game while the process
    // stays alive. Register once, on thread creation, not on every batch.
    inline static thread_local FrameWorker** session_{};
    FrameWorker** link_{};
    FrameWorker* next_{};
    const char* name_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::thread thread_;
    std::function<void()> task_;
    std::exception_ptr error_;
    enum class State { idle, pending, done, stop };
    State state_=State::idle;
    bool disabled_=false;

    void Run() {
        if(startup_)startup_(name_);
#if defined(__ANDROID__) || defined(__linux__)
        pthread_setname_np(pthread_self(),name_);
#elif defined(__APPLE__)
        pthread_setname_np(name_);
#endif
        std::unique_lock lock(mutex_);
        for(;;){
            changed_.wait(lock,[&]{return state_==State::pending || state_==State::stop;});
            if(state_==State::stop)return;
            auto task=std::move(task_);
            lock.unlock();
            std::exception_ptr failure;
            try{task();}catch(...){failure=std::current_exception();}
            task=nullptr;
            lock.lock();
            error_=std::move(failure);
            state_=State::done;
            changed_.notify_one();
        }
    }
public:
    // Optional port policy, installed on the owner thread before first use.
    // The worker itself owns the thread-local call (e.g. affinity selection).
    static void SetThreadStartup(ThreadStartup startup) noexcept { startup_=startup; }
    // Use a string literal so the name also survives lazy startup.
    explicit FrameWorker(const char* name="PAL4-Frame") noexcept:name_(name){}
    FrameWorker(const FrameWorker&)=delete;
    FrameWorker& operator=(const FrameWorker&)=delete;
    ~FrameWorker(){Stop();}
private:
    void Stop() noexcept {
        if(!thread_.joinable())return;
        try{Wait();}catch(...){}
        {
            std::lock_guard lock(mutex_);
            state_=State::stop;
            changed_.notify_one();
        }
        thread_.join();
        if(link_){
            *link_=next_;
            if(next_)next_->link_=link_;
            link_=nullptr;next_=nullptr;
        }
        state_=State::idle;
    }
public:
    // Start and end on the producer. Short-lived workers unlink themselves;
    // retained ones (e.g. a thread-local palette cache) can start again.
    class Session final {
        FrameWorker* head_{};
        FrameWorker** previous_=std::exchange(session_,&head_);
    public:
        Session()=default;
        Session(const Session&)=delete;
        Session& operator=(const Session&)=delete;
        ~Session(){
            session_=previous_;
            while(head_)head_->Stop();
        }
    };
    static bool Enabled() noexcept {
        static const bool enabled=[]{
            const auto* value=std::getenv("PAL4_FRAME_WORKERS");
            if(value)return value[0]!='0';
            return startup_ || std::thread::hardware_concurrency()!=1;
        }();
        return enabled;
    }
    // A false result leaves the caller responsible for executing the batch.
    bool Submit(std::function<void()> task){
        if(!task || disabled_ || !Enabled())return false;
        std::lock_guard lock(mutex_);
        if(state_!=State::idle)return false;
        if(!thread_.joinable()){
            try{thread_=std::thread([this]{Run();});}
            catch(...){disabled_=true;return false;}
            if(session_){
                link_=session_;
                next_=std::exchange(*link_,this);
                if(next_)next_->link_=&next_;
            }
        }
        task_=std::move(task);
        state_=State::pending;
        changed_.notify_one();
        return true;
    }
    void Wait(){
        std::unique_lock lock(mutex_);
        changed_.wait(lock,[&]{return state_!=State::pending;});
        auto failure=std::exchange(error_,{});
        state_=State::idle;
        lock.unlock();
        if(failure)std::rethrow_exception(failure);
    }
};
}
