#include "app/sdl/recorder_session.h"
#include "app/sdl/recorder_codec.h"
#include "app/sdl/mod_recorder.h"
#include "app/sdl/recorder_budget.h"
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#if defined(__ANDROID__)
#include <android/log.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/syscall.h>
#endif
#endif

namespace pal4::sdl_game::recording {
namespace {
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
using Time=Clock::time_point;
using namespace std::chrono_literals;
constexpr std::size_t capacity=3;

bool hasSpace(const fs::path& root,std::uint64_t frames){
    return HasRecordingReserve(fs::space(root).available,frames);
}
void checkFolder(const fs::path& root){
    auto info=fs::symlink_status(root);
    if(!fs::is_directory(info)||fs::is_symlink(info))throw std::runtime_error("recording directory");
#ifdef _WIN32
    const auto attrs=GetFileAttributesW(root.c_str());
    if(attrs==INVALID_FILE_ATTRIBUTES||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))
        throw std::runtime_error("recording junction");
#endif
}
std::string createClip(const fs::path& root){
    fs::create_directory(root);
    checkFolder(root);
    if(!hasSpace(root,0))throw std::runtime_error("disk reserve");
    const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    for(int i=0;i<32;++i){
        auto id="clip-"+std::to_string(now)+"-"+std::to_string(i);
        if(fs::create_directory(root/id)){checkFolder(root/id);return id;}
    }
    throw std::runtime_error("clip name");
}

// Atomic no-replace publication inside the directory created by this job.
// false means the final file is valid but its extra temporary name remained.
bool publish(const fs::path& temporary,const fs::path& destination){
    checkFolder(destination.parent_path());
    if(!fs::is_regular_file(fs::symlink_status(temporary)))throw std::runtime_error("invalid temporary recording");
#ifdef _WIN32
    if(!MoveFileExW(temporary.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH))throw std::runtime_error("recording publication");
    return true;
#else
#if defined(__ANDROID__) && defined(SYS_renameat2)
    // Emulated storage commonly rejects hard links. Both names belong to one
    // new clip directory; never use access()+rename() which can clobber a file.
    if(temporary.parent_path()!=destination.parent_path() ||
       temporary.filename()!="pending.mp4" || destination.filename()!="silent.mp4")
        throw std::runtime_error("invalid recording names");
    const int parent=::open(destination.parent_path().c_str(),O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if(parent<0)throw std::runtime_error("recording parent");
    constexpr unsigned noReplace=1u; // Linux UAPI RENAME_NOREPLACE
    const bool renamed=::syscall(SYS_renameat2,parent,"pending.mp4",parent,"silent.mp4",noReplace)==0;
    const int code=errno;
    if(renamed)(void)::fsync(parent);
    ::close(parent);
    if(renamed)return true;
    __android_log_print(ANDROID_LOG_WARN,"PAL4","recording renameat2 refused errno=%d",code);
    if(code!=ENOSYS && code!=EOPNOTSUPP && code!=EINVAL && code!=EPERM)
        throw std::runtime_error("recording publication");
    // Unsupported kernel/filesystem: the old no-clobber primitive or failure.
#endif
    if(::link(temporary.c_str(),destination.c_str())!=0){
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_ERROR,"PAL4","recording link refused errno=%d",errno);
#endif
        throw std::runtime_error("recording publication");
    }
    return ::unlink(temporary.c_str())==0;
#endif
}

// Single encoder thread, zero Vulkan access. Only the tiny queue is locked.
// The producer signals finish and polls done; no joining during normal capture.
struct Job {
    fs::path root;
    int w,h,rate;
    std::atomic<bool> ready{},done{},lowSpace{};
    std::atomic<std::uint64_t> frames{};
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<Frame> queue;
    bool closed{};
    std::string file;
    const char* error="encoder failed";
    std::thread thread;

    Job(fs::path base,int width,int height,int targetRate):root(std::move(base)),w(width),h(height),rate(targetRate),
        thread([this]{run();}){}
    ~Job(){close();if(thread.joinable())thread.join();}
    void close(){
        {std::lock_guard lock(mutex);closed=true;}
        cv.notify_one();
    }
    bool full(){
        std::lock_guard lock(mutex);
        return queue.size()>=capacity;
    }
    void push(Frame f){
        {std::lock_guard lock(mutex);queue.emplace_back(std::move(f));}
        cv.notify_one();
    }
    std::optional<Frame> next(){
        std::unique_lock lock(mutex);
        cv.wait(lock,[&]{return closed||!queue.empty();});
        if(queue.empty())return {};
        Frame frame=std::move(queue.front());queue.pop_front();
        return frame;
    }
    void run() noexcept {
        fs::path dir,tmp;std::string id;std::unique_ptr<Codec> writer;
        try {
            error="storage unavailable";id=createClip(root);
            dir=root/id;tmp=dir/"pending.mp4";
            error="AVC encoder unavailable";writer=OpenEncoder(tmp,w,h,rate);ready=true;
            error="empty recording";auto f=next();if(!f)throw std::runtime_error("empty");
            const auto offset=f->us;
            do {
                auto following=next();const auto duration=following?following->us-f->us:1'000'000/rate;
                f->us-=offset;error="AVC sample failed";writer->write(*f,duration);
                if((++frames%rate)==0 && !hasSpace(root,frames.load())){lowSpace=true;break;}
                f=std::move(following);
            }while(f);
            error="MP4 finalization failed";writer->finish();writer.reset();
            if(fs::file_size(tmp)<128)throw std::runtime_error("empty finalized MP4");
            error="MP4 publication failed";
            const bool cleaned=publish(tmp,dir/"silent.mp4");file="recordings/"+id+"/silent.mp4";
            error=cleaned?nullptr:"recording saved; temporary cleanup failed";
        } catch(...) {
            // Preserve a valid partial clip when the encoder can still close
            // its own temporary file. Never claim success for failed finalize.
            bool recovered=false;
            if(writer && frames.load() && !id.empty())try {
                writer->finish();writer.reset();
                if(fs::file_size(tmp)>=128){(void)publish(tmp,dir/"silent.mp4");
                    file="recordings/"+id+"/silent.mp4";error="recording interrupted; partial saved";recovered=true;}
            }catch(...){}
            if(!recovered){writer.reset();std::error_code ec;
                if(!tmp.empty())fs::remove(tmp,ec);if(!dir.empty())fs::remove(dir,ec);}
        }
        done=true;
    }
};

// Fence inserted on the graphics queue only after SubmitAndPresent. A dropped
// frame never arms its fence. Shared callbacks keep storage alive on unwinding.
struct Slot {
    vulkan::Host& host;
    VkFence fence{};
    std::unique_ptr<vulkan::PendingFrameCapture> staging;
    enum Phase { free,scheduled,recorded,submitted,failed } phase=free;
    std::int64_t us{};
    explicit Slot(vulkan::Host& h):host(h){
        VkFenceCreateInfo ci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        if(vkCreateFence(host.device(),&ci,nullptr,&fence)!=VK_SUCCESS)
            throw std::runtime_error("capture fence");
    }
    ~Slot(){
        if(phase==submitted)vkWaitForFences(host.device(),1,&fence,VK_TRUE,UINT64_MAX);
        else if(phase==recorded||phase==failed)try {host.WaitIdle();}catch(...) {}
        vkDestroyFence(host.device(),fence,nullptr);
    }
    void record(bool clean) noexcept {
        try {staging->Record(clean);phase=recorded;}catch(...){phase=failed;}
    }
    void submittedFrame() noexcept {
        if(phase!=recorded)return;
        phase=failed;
        try {
            VkSubmitInfo marker{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            if(vkQueueSubmit(host.queue(),1,&marker,fence)==VK_SUCCESS)phase=submitted;
        }catch(...) {}
    }
};
}

struct Session::Impl final: Endpoint {
    vulkan::Host& host;
    portable::RenderDevice& device;
    fs::path root;
    std::string owner;
    State state{"idle",{},{}};
    std::unique_ptr<Job> job;
    std::array<std::shared_ptr<Slot>,2> slots{};
    Time start{},next{};
    unsigned head{},count{};
    bool allowed{},active{},stopping{},clean{};
    const char* failure{};
    Impl(vulkan::Host& h,portable::RenderDevice& d,const fs::path& user):
        host(h),device(d),root(user.empty()?fs::path{}:user/"recordings"){}
    ~Impl(){
        if(!active)return;
        stopping=true;
        try {poll(true);}catch(...) {}
        slots={};
        job.reset();
    }
    bool request(std::string_view who,std::string_view action) override {
        if(action=="stop"){
            if(!active||owner!=who)return false;
            stopping=true;
            return true;
        }
        if(!allowed||active||root.empty())return false;
        owner=who;clean=action=="start-clean";
        state={"starting",{},{}};
        start=next=Clock::now();
        head=count=0;
        failure=nullptr;
        stopping=false;
        active=true;
        return true;
    }
    State status(std::string_view who)const override {
        if(root.empty())return {"unavailable",{},{}};
        if(owner!=who)return {active?"busy":"idle",{},{}};
        auto s=state;
        if(active){
            if(job)s.frames=job->frames.load();
            if(stopping)s.phase="stopping";
            else if(job&&job->ready)s.phase="recording";
        }
        return s;
    }
    void fail() noexcept {
        stopping=true;
        failure="Vulkan readback";
    }
    void capture(bool cleanPhase){
        if(!active||stopping||clean!=cleanPhase)return;
        const auto now=Clock::now();
        if(now<next)return;
        const auto delta=std::chrono::duration_cast<std::chrono::microseconds>(now-start).count();
        const auto samplePeriod=1'000'000/SamplingRate(clean);
        next=start+std::chrono::microseconds((delta/samplePeriod+1)*samplePeriod);
        if(count>=slots.size()||(job&&job->full())){++state.dropped;return;}
        const auto source=host.extent();
        const auto area=vulkan::ActiveViewport(device).extent;
        if(!area.width||!area.height||std::uint64_t(source.width)*source.height>pixelsLimit){
            failure="capture resolution";
            stopping=true;
            return;
        }
        if(!job){
            const double scale=(std::min)({(clean?1920.:1024.)/area.width,(clean?1080.:768.)/area.height,1.});
            const int w=int(area.width*scale/2)*2,h=int(area.height*scale/2)*2;
            if(w<128||h<128){fail();return;}
            job=std::make_unique<Job>(root,w,h,SamplingRate(clean));
        }
        const double aspect=(double(area.width)*job->h)/(double(area.height)*job->w);
        if(aspect<.94||aspect>1.06){stopping=true;return;}
        auto& slot=slots[(head+count)%slots.size()];
        if(!slot)slot=std::make_shared<Slot>(host);
        if(slot->staging&&!slot->staging->PrepareReuse(device))slot->staging.reset();
        if(!slot->staging)
            slot->staging=std::make_unique<vulkan::PendingFrameCapture>(host,device,job->w,job->h);
        if(vkResetFences(host.device(),1,&slot->fence)!=VK_SUCCESS){fail();return;}
        slot->us=delta;
        slot->phase=Slot::scheduled;
        if(clean)
            vulkan::SplitFrameForSceneCapture(device,[s=slot]{s->record(true);},[s=slot]{s->submittedFrame();});
        else
            vulkan::SetFrameCaptureHooks(device,[s=slot]{s->record(false);},[s=slot]{s->submittedFrame();});
        ++count;
    }
    void poll(bool wait){
        while(count){
            auto& s=slots[head];
            if(s->phase==Slot::submitted){
                const auto rc=wait?vkWaitForFences(host.device(),1,&s->fence,VK_TRUE,UINT64_MAX)
                                  :vkGetFenceStatus(host.device(),s->fence);
                if(rc==VK_NOT_READY)return;
                if(rc!=VK_SUCCESS){fail();s.reset();}
                else {
                    s->phase=Slot::free;
                    if(job->done||job->full())++state.dropped;
                    else try {job->push({s->us,s->staging->ReadSubmitted(s->fence)});}
                         catch(...){fail();}
                }
            }else{
                if(s.use_count()>1&&!wait)return; // callbacks still attached
                if(s->phase==Slot::failed)fail();
                s.reset();
                ++state.dropped;
            }
            head=(head+1)%slots.size();
            --count;
        }
    }
    void tick(bool ok){
        allowed=ok;
        if(!active)return;
        if(!ok||(job&&job->done))stopping=true;
        poll(false);
        if(!stopping||count)return;
        slots={};
        if(job){
            job->close();
            if(!job->done)return;
            state.frames=job->frames.load();
            if(job->error&&!failure)failure=job->error;
            if(job->lowSpace)state.error="storage reserve reached; clip saved";
            if(!job->file.empty())state.file=std::move(job->file);
            job.reset();
        }else if(!failure)failure="no game frame";
        state.phase=failure?"error":"saved";
        if(failure)state.error=failure;
#if defined(__ANDROID__)
        __android_log_print(failure?ANDROID_LOG_ERROR:ANDROID_LOG_INFO,"PAL4",
            "recording phase=%s frames=%llu dropped=%llu error=%s",state.phase.c_str(),
            static_cast<unsigned long long>(state.frames),static_cast<unsigned long long>(state.dropped),
            state.error.c_str());
#endif
        active=false;
    }
};

Session::Session(vulkan::Host& host,portable::RenderDevice& device,const fs::path& user):
    impl(std::make_unique<Impl>(host,device,user)){endpoint=impl.get();}
Session::~Session(){endpoint=nullptr;}
void Session::tick(bool allowed) noexcept {try{impl->tick(allowed);}catch(...){impl->fail();}}
void Session::stop() noexcept {if(impl->active)impl->stopping=true;}
void Session::capture(bool cleanPhase) noexcept {try{impl->capture(cleanPhase);}catch(...){impl->fail();}}
}
