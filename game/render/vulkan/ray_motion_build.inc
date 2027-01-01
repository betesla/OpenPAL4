// Included once from ray_scene.cpp, in pal4::vulkan::ray. Each live submission
// slot has different storage. The command recording the receiver already names
// this slot's TLAS when later actor draws supply the actual posed triangles.
class DynamicScene {
    Device& d;
    Structure movable,combined;
    Buffer vertices,instances,scratch;
    std::unique_ptr<Buffer> records;
    Build b{VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR,0};
    Build a{VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,0};
    VkCommandPool pool{};
    VkCommandBuffer fallback{},dynamic{};
    VkDeviceAddress work{};
    std::uint32_t capacity{},sample{},pose{};
    bool traced{},failed{};

    void record(VkCommandBuffer command,bool withObjects){
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        check(vkBeginCommandBuffer(command,&begin));
        constexpr auto stage=VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
        constexpr auto read=VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
        constexpr auto write=VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=read|write;barrier.dstAccessMask=read|write;
        if(withObjects)b.record(d,command,work);
        // Static BLAS may have been built by another command in this submit.
        // Also make the dynamic BLAS visible and order scratch reuse.
        vkCmdPipelineBarrier(command,stage,stage,0,1,&barrier,0,nullptr,0,nullptr);
        a.range.primitiveCount=withObjects?2u:1u;
        a.record(d,command,work);
        barrier.srcAccessMask=write;barrier.dstAccessMask=read;
        vkCmdPipelineBarrier(command,stage,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
        check(vkEndCommandBuffer(command));
    }
public:
    CastList list;
    explicit DynamicScene(Device& device):d(device),movable(device),combined(device),
        vertices(device),instances(device),scratch(device){}
    ~DynamicScene(){if(pool)vkDestroyCommandPool(d.dev,pool,nullptr);}
    DynamicScene(const DynamicScene&)=delete;
    void init(const Structure& world,std::uint32_t limit){
        require(limit>0 && limit<=65536 && limit<=d.rt.maxPrimitives && d.rt.maxInstances>=2);
        capacity=limit;
        constexpr auto input=VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        vertices.init(VkDeviceSize(limit)*3*sizeof(Position),input,true);
        require(vertices.address%4==0);
        b.geometry.geometryType=VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        b.geometry.flags=VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& triangles=b.geometry.geometry.triangles;
        triangles={VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR};
        triangles.vertexFormat=VK_FORMAT_R32G32B32_SFLOAT;
        triangles.vertexData.deviceAddress=vertices.address;triangles.vertexStride=sizeof(Position);
        triangles.maxVertex=3*limit-1;triangles.indexType=VK_INDEX_TYPE_NONE_KHR;
        b.info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
        b.range.primitiveCount=limit;
        const auto first=b.allocate(movable);
        std::array<VkAccelerationStructureInstanceKHR,2> data{};
        for(auto& i:data){
            i.transform.matrix[0][0]=i.transform.matrix[1][1]=i.transform.matrix[2][2]=1.f;
            i.flags=VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            i.mask=0xff;
        }
        data[0].accelerationStructureReference=world.address();
        data[1].accelerationStructureReference=movable.address();
        data[1].instanceCustomIndex=1;
        instances.init(sizeof(data),input,true);require(instances.address%16==0);
        instances.store(data.data(),sizeof(data));
        a.geometry.geometryType=VK_GEOMETRY_TYPE_INSTANCES_KHR;
        auto& desc=a.geometry.geometry.instances;
        desc={VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
        desc.data.deviceAddress=instances.address;
        a.info.flags=VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
        a.range.primitiveCount=2;
        const auto second=a.allocate(combined);
        const auto need=std::max<VkDeviceSize>(1,std::max(first,second));
        const auto alignment=d.rt.scratchAlignment;
        require(alignment && alignment<=deviceLimit && need<=deviceLimit-alignment);
        scratch.init(need+alignment-1,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        work=aligned(scratch.address,alignment);
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;pci.queueFamilyIndex=d.host.queueFamily();
        VkCommandPool next{};check(vkCreateCommandPool(d.dev,&pci,nullptr,&next));pool=next;
        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;alloc.commandPool=pool;alloc.commandBufferCount=2;
        std::array<VkCommandBuffer,2> commands{};
        check(vkAllocateCommandBuffers(d.dev,&alloc,commands.data()));
        fallback=commands[0];dynamic=commands[1];
        // Never return an unbuildable descriptor. If a later upload or
        // recording fails this command still builds the exact same TLAS
        // handle with the immutable world instance alone.
        record(fallback,false);
        note("dynamic-slot",capacity,vertices.bytes+instances.bytes+scratch.bytes+
             combined.storage.bytes+movable.storage.bytes);
    }
    VkDescriptorBufferInfo surface()const noexcept{
        return records?VkDescriptorBufferInfo{records->buffer,0,capacity*sizeof(HitRecord)}:VkDescriptorBufferInfo{};
    }
    bool attempted{};
    void begin(bool shading){
        if(!shading){records.reset();attempted=false;}
        if(shading && !attempted){
            attempted=true;
            try{
                auto next=std::make_unique<Buffer>(d);
                next->init(capacity*sizeof(HitRecord),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
                records=std::move(next);
            }catch(...){note("dynamic-material-fallback",0,0);}
        }
        list.start(capacity,bool(records));traced=failed=false;pose=0;
    }
    VkAccelerationStructureKHR handle()const noexcept{return combined.object;}
    VkCommandBuffer finish()noexcept{
        try{
            auto positions=list.finish();
            if(positions.empty()){
                if(queryaudit::capture)queryaudit::capture->finish(&list,positions,0,0,list.masked,list.dropped);
                return fallback;
            }
            require(positions.size()/3<=capacity);
            vertices.store(positions.data(),positions.size_bytes());
            if(records){
                require(list.actorHits.size()==positions.size()/3);
                records->store(list.actorHits.data(),list.actorHits.size()*sizeof(HitRecord));
            }
            b.range.primitiveCount=static_cast<std::uint32_t>(positions.size()/3);
            check(vkResetCommandBuffer(dynamic,0));
            record(dynamic,true);
            traced=true;
            if(queryaudit::capture)queryaudit::capture->finish(&list,positions,list.actorCount,list.objectCount,
                                                               list.masked,list.dropped);
            if(sample<3 || sample%120==0)pose=CastList::fingerprint(positions);
            return dynamic;
        }catch(...){
            if(queryaudit::capture)queryaudit::capture->reject("motion-rejected");
            failed=true;return fallback;
        }
    }
    void submitted()noexcept{
        ++sample;
        if(sample>3 && sample%120!=1)return;
        char msg[232]{};
        std::snprintf(msg,sizeof msg,"dynamic-%s slot=%u posed=%u objects=%u masked=%u dropped=%u hash=%08x",
                      failed?"rejected":traced?"submitted":"empty",d.host.frameSlot(),
                      list.actorCount,list.objectCount,list.masked,list.dropped,pose);
        note(msg,traced?(list.actorCount+list.objectCount):0,vertices.bytes+instances.bytes+scratch.bytes+
             combined.storage.bytes+movable.storage.bytes);
    }
};

struct MotionSlot {
    std::uint32_t requested{};
    std::unique_ptr<DynamicScene> data;
    DynamicScene* acquire(Device& d,const Structure& world,std::uint32_t count,bool shading)noexcept{
        if(count!=requested){
            requested=count;data.reset();
            if(count){
                const auto maximum=static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(count,d.rt.maxPrimitives));
                auto attempt=[&](std::uint32_t n)noexcept{
                    try{
                        auto scene=std::make_unique<DynamicScene>(d);
                        scene->init(world,n);data=std::move(scene);return true;
                    }catch(...){return false;}
                };
                if(!attempt(maximum) && (maximum<=4096 || !attempt(4096)))
                    note("dynamic-budget-fallback",0,0);
            }
        }
        if(data)data->begin(shading);
        return data.get();
    }
};
