// Android shell or self-instrumented test. No window or game data required.
#ifdef PAL4_POST_APK
#include <jni.h>
#if !defined(__aarch64__) && !defined(__x86_64__)
#error Unsupported test APK architecture
#endif
#endif
#include "core/mods/mods.h"
#include "render/vulkan/mods/post_gpu.h"
#include "render/vulkan/mods/post_graph.h"
#include "render/vulkan/vulkan_host.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
using namespace pal4;
using mods::Json;
using Pixels=std::vector<unsigned char>;
static_assert(vulkan::kMainImageLayout==VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
constexpr VkExtent2D size{256,128};
constexpr auto bytes=size.width*size.height*4;
void require(bool ok,const std::string& why){if(!ok)throw std::runtime_error(why);}
void check(VkResult v){require(v==VK_SUCCESS,"VkResult "+std::to_string(v));}
class Target final:public vulkan::Host {
    VkInstance instance{};
    VkPhysicalDevice gpu{};
    VkDevice dev{};
    VkQueue q{};
    unsigned family{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    VkImage image{};
    VkImageView view{};
    VkBuffer io{};
    VkDeviceMemory storage{},staging{};
    unsigned char* mapped{};
    VkDeviceMemory allocate(VkMemoryRequirements r,VkMemoryPropertyFlags flags){
        VkPhysicalDeviceMemoryProperties m{};
        vkGetPhysicalDeviceMemoryProperties(gpu,&m);
        for(unsigned i=0;i<m.memoryTypeCount;++i){
            if((r.memoryTypeBits&(1u<<i)) && (m.memoryTypes[i].propertyFlags&flags)==flags){
                VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                a.allocationSize=r.size;a.memoryTypeIndex=i;
                VkDeviceMemory result{};
                check(vkAllocateMemory(dev,&a,nullptr,&result));
                return result;
            }
        }
        throw std::runtime_error("no compatible memory type");
    }
public:
    void init(){
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName="PAL4 VK post test";
        app.pEngineName="PAL4 VK";
        app.apiVersion=VK_API_VERSION_1_1;
        VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ic.pApplicationInfo=&app;
        check(vkCreateInstance(&ic,nullptr,&instance));
        unsigned count{};
        check(vkEnumeratePhysicalDevices(instance,&count,nullptr));
        require(count,"no Android Vulkan device");
        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance,&count,devices.data()));
        gpu=devices.front();
        vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,nullptr);
        std::vector<VkQueueFamilyProperties> props(count);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,props.data());
        while(family<count && !(props[family].queueFlags&VK_QUEUE_GRAPHICS_BIT))++family;
        require(family<count,"no graphics queue");
        float priority=1.f;
        VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qc.queueFamilyIndex=family;qc.queueCount=1;qc.pQueuePriorities=&priority;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;
        check(vkCreateDevice(gpu,&dc,nullptr,&dev));
        vkGetDeviceQueue(dev,family,0,&q);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pc.queueFamilyIndex=family;
        check(vkCreateCommandPool(dev,&pc,nullptr,&pool));
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool=pool;ca.commandBufferCount=1;
        check(vkAllocateCommandBuffers(dev,&ca,&cmd));
        VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        im.imageType=VK_IMAGE_TYPE_2D;im.format=format();im.extent={size.width,size.height,1};
        im.mipLevels=1;im.arrayLayers=1;im.samples=VK_SAMPLE_COUNT_1_BIT;
        im.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        check(vkCreateImage(dev,&im,nullptr,&image));
        VkMemoryRequirements r{};
        vkGetImageMemoryRequirements(dev,image,&r);
        storage=allocate(r,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkBindImageMemory(dev,image,storage,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=image;vi.format=format();vi.viewType=VK_IMAGE_VIEW_TYPE_2D;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        check(vkCreateImageView(dev,&vi,nullptr,&view));
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size=bytes;bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        check(vkCreateBuffer(dev,&bi,nullptr,&io));
        vkGetBufferMemoryRequirements(dev,io,&r);
        staging=allocate(r,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkBindBufferMemory(dev,io,staging,0));
        void* p{};check(vkMapMemory(dev,staging,0,bytes,0,&p));mapped=static_cast<unsigned char*>(p);
    }
    ~Target()override{
        if(dev){
            vkDeviceWaitIdle(dev);
            if(mapped)vkUnmapMemory(dev,staging);
            vkDestroyCommandPool(dev,pool,nullptr);
            vkDestroyImageView(dev,view,nullptr);vkDestroyImage(dev,image,nullptr);
            vkDestroyBuffer(dev,io,nullptr);
            vkFreeMemory(dev,staging,nullptr);vkFreeMemory(dev,storage,nullptr);
            vkDestroyDevice(dev,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
    Pixels draw(vulkan::PostDevice& post){
        for(unsigned y=0;y<size.height;++y)for(unsigned x=0;x<size.width;++x){
            auto p=mapped+(y*size.width+x)*4;
            p[0]=x;p[1]=2*y;p[2]=((x/16+y/16)%2)?230:54;p[3]=255;
        }
        BeginFrame();
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        VkBufferImageCopy region{};region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        region.imageExtent={size.width,size.height,1};
        vkCmdCopyBufferToImage(cmd,io,image,b.newLayout,1,&region);
        b.oldLayout=b.newLayout;b.newLayout=vulkan::kMainImageLayout;
        b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        post.record(*this);
        VkMemoryBarrier sync{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        sync.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_TRANSFER_READ_BIT;
        sync.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&sync,0,nullptr,0,nullptr);
        vkCmdCopyImageToBuffer(cmd,image,b.newLayout,io,1,&region);
        sync.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;sync.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&sync,0,nullptr,0,nullptr);
        SubmitAndPresent();
        return Pixels(mapped,mapped+bytes);
    }
    bool BeginFrame()override{
        check(vkResetCommandPool(dev,pool,0));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        check(vkBeginCommandBuffer(cmd,&begin));return true;
    }
    void SubmitAndPresent()override{
        check(vkEndCommandBuffer(cmd));
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};info.commandBufferCount=1;info.pCommandBuffers=&cmd;
        check(vkQueueSubmit(q,1,&info,VK_NULL_HANDLE));WaitIdle();
    }
    void DiscardFrame()override{}
    void BeginOffscreen()override{BeginFrame();}
    void SubmitOffscreen()override{SubmitAndPresent();}
    void Resize()override{}
    void SetUncappedPresentation(bool)override{}
    VkPresentModeKHR presentationMode()const noexcept override{return VK_PRESENT_MODE_FIFO_KHR;}
    void WaitIdle()override{check(vkDeviceWaitIdle(dev));}
    void WaitFrameSubmission()override{WaitIdle();}
    void BindSwapchainRetirement(std::function<void()>)override{}
    void UnbindSwapchainRetirement()noexcept override{}
    VkDevice device()const noexcept override{return dev;}
    VkPhysicalDevice physicalDevice()const noexcept override{return gpu;}
    VkQueue queue()const override{return q;}
    std::uint32_t queueFamily()const noexcept override{return family;}
    VkCommandBuffer commandBuffer()const noexcept override{return cmd;}
    VkImage currentImage()const noexcept override{return image;}
    VkImageView currentImageView()const noexcept override{return view;}
    VkFormat format()const noexcept override{return VK_FORMAT_R8G8B8A8_UNORM;}
    VkExtent2D extent()const noexcept override{return size;}
};
std::shared_ptr<const vkmods::PostGraph> load(const std::filesystem::path& root,Json& report){
    const auto lock=mods::read_json(root/"profile.lock");
    const auto lib=mods::discover(root/"library",mods::read_json(root/"trust.json"));
    require(lib.size()==lock.at("packages").size(),"unexpected library size");
    for(auto& [id,p]:lib)
        require(p.manifest.at("digest")==lock.at("packages").at(id).at("digest"),"wrong digest "+id);
    report["lockSha256"]=mods::sha256(lock.dump());
    std::vector<vkmods::PostSource> sources;
    for(const auto& [key,provider]:lock.at("resources").items()){
        if(!key.starts_with("render/pass/"))continue;
        auto id=provider.get<std::string>();
        const auto& p=lib.at(id);
        sources.push_back({key,id,p.files.at(p.manifest.at("resources").at(key).get<std::string>())});
    }
    return vkmods::CompilePostGraph(std::move(sources));
}
std::string save(const std::filesystem::path& root,const std::string& name,const Pixels& pixels){
    const auto ptr=reinterpret_cast<const char*>(pixels.data());
    std::ofstream out(root/(name+".rgba"),std::ios::binary);
    out.write(ptr,pixels.size());out.close();require(out.good(),"readback write");
    return mods::sha256(std::string_view(ptr,pixels.size()));
}
Json run(const std::filesystem::path& root){
    Target host;host.init();
    VkPhysicalDeviceProperties device{};
    vkGetPhysicalDeviceProperties(host.physicalDevice(),&device);
    Json proof={{"device",device.deviceName},{"type",int(device.deviceType)},{"vendor",device.vendorID},
                {"driver",device.driverVersion},{"width",size.width},{"height",size.height}};
    vulkan::PostDevice post;
    const auto baseline=host.draw(post);
    proof["baseline"]=save(root,"baseline",baseline);
    Pixels prior;
    for(std::string id:{"bloom","halation"}){
        auto& row=proof[id];
        auto graph=load(root/id,row);
        require(graph && graph->plan.slots==2 && graph->plan.barriers.size()==3 &&
                graph->passes.back().origin=="demo."+id+"/render/pass/composite","wrong plan");
        vkmods::PublishPostGraph(graph);
        auto result=host.draw(post);
        require(result==host.draw(post),"repeat changed");
        const auto& s=vkmods::PostGraphStatus();
        require(s.error.empty() && s.frames==2 && s.bytes && result!=baseline && result!=prior,"GPU pass failed "+s.error);
        row["order"]=graph->plan.order;row["origins"]=s.origins;row["bytes"]=s.bytes;row["frames"]=s.frames;
        row["hash"]=save(root,id,result);prior=std::move(result);
        if(id=="bloom"){
            // A damaged binding graph must fail GPU preflight *before* any
            // draw is recorded, preserving the last good immutable pipeline.
            auto bad=std::make_shared<vkmods::PostGraph>(*graph);
            bad->passes.front().inputs={bad->passes.front().output};
            vkmods::PublishPostGraph(bad);
            const auto fallback=host.draw(post);
            require(fallback==prior && vkmods::PostGraphStatus().error=="post input aliases output",
                    "invalid sampled-image binding replaced the last good frame");
            row["rejected"]=vkmods::PostGraphStatus().error;
            row["fallback"]=mods::sha256(std::string_view(reinterpret_cast<const char*>(fallback.data()),fallback.size()));
        }
    }
    vkmods::PublishPostGraph({});
    auto restored=host.draw(post);
    require(restored==baseline,"unload did not restore pixels");
    proof["restored"]=save(root,"restored",restored);
    proof["ok"]=true;
    return proof;
}
}
#ifdef PAL4_POST_APK
extern "C" JNIEXPORT void JNICALL
Java_org_pal4_probe_post_Probe_runProbe(JNIEnv* env,jclass,jstring path)try{
    const char* value=env->GetStringUTFChars(path,nullptr);
    if(!value)return;
    struct Release {
        JNIEnv* env;jstring path;const char* value;
        ~Release(){env->ReleaseStringUTFChars(path,value);}
    } release{env,path,value};
    const std::filesystem::path root(value);
    auto proof=run(root);
#ifdef __aarch64__
    proof["compiledAbi"]="arm64-v8a";
#else
    proof["compiledAbi"]="x86_64";
#endif
    std::ofstream out(root/"proof.json",std::ios::binary);
    out<<proof.dump();out.close();require(out.good(),"proof write");
}catch(const std::exception& e){
    if(auto cls=env->FindClass("java/lang/IllegalStateException"))env->ThrowNew(cls,e.what());
}catch(...){
    if(auto cls=env->FindClass("java/lang/IllegalStateException"))env->ThrowNew(cls,"native probe failed");
}
#else
int main()try{
    std::cout<<run(".").dump()<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
#endif
