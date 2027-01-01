// Included inside Slot. The capture mapping, descriptor and readback have the
// same fence lifetime. Never depend on the current scene or TLS at retirement.
std::unique_ptr<queryaudit::Mapping> queryMap;
const char* queryFailure{};
static void bindQuery(DirectionalReadback& report,const queryaudit::Mapping* map)noexcept{
    auto& s=static_cast<Slot&>(report);
    if(!s.wide){s.queryFailure="audit-storage";return;}
    if(!map){s.queryFailure="no-collector";return;}
    if(map->key.serial!=s.auditKey.serial || map->key.frame!=s.auditKey.frame){
        s.queryFailure="key-mismatch";return;
    }
    s.queryMap.reset(new(std::nothrow) queryaudit::Mapping(*map));
    if(!s.queryMap){s.queryFailure="no-map-memory";return;}
    const auto gpu=queryaudit::upload(*map);
    static_assert(offsetof(Data,exactVertices)==784 && offsetof(Data,exactVertices)+sizeof(gpu)==queryaudit::captureBytes);
    std::memcpy(static_cast<char*>(s.mapped)+offsetof(Data,exactVertices),&gpu,sizeof gpu);
    if(!s.coherent){
        auto r=s.range();
        if(vkFlushMappedMemoryRanges(s.dev,1,&r)!=VK_SUCCESS){
            s.prefixValid=false;s.queryFailure="flush";return;
        }
    }
    s.queryFailure=map->fault;
}
void queryReport(bool valid)const noexcept{
    using namespace queryaudit;
    const char* kind=pipeline->points?"points":pipeline->bounce?"bounce":"sun";
    const char* failure=queryFailure;
    if(!valid && !failure)failure=prefixValid?"invalidate":"prefix-flush";
    if(!queryMap && !failure)failure="not-bound";
    Gpu gpu{};
    std::array<Word,4> hits{};
    if(valid && queryMap){
        Data data{};std::memcpy(&data,mapped,bufferBytes());
        std::memcpy(&gpu,static_cast<const char*>(mapped)+offsetof(Data,exactVertices),sizeof gpu);
        if(pipeline->points)hits[0]=data.pointHits;
        else if(pipeline->bounce)hits={data.reflectionHits,data.indirectHits,data.obstructions,data.pointHits};
        else hits[0]=data.hits;
        if(!failure)failure=queryaudit::verify(*queryMap,gpu,hits);
        if(!failure){
            // Cross-check the independent per-instance counters. Unknown
            // provenance is allowed, but cannot be credited to any range.
            const Word lane=pipeline->bounce?3u:0u;
            const Word dynamic=(pipeline->points || pipeline->bounce)?data.pointMovingHits:data.dynamicHits;
            const Word fixed=gpu.bins[lane*width+staticBin];
            if(std::uint64_t(dynamic)+fixed!=hits[lane])failure="instance-mismatch";
            if(!pipeline->points && !pipeline->bounce){
                std::uint64_t actor=0,object=0;
                for(Word i=0;i<queryMap->count;++i){
                    if(queryMap->item[i].first<queryMap->actors)actor+=gpu.bins[i];
                    else object+=gpu.bins[i];
                }
                if(actor>data.actorHits || object+data.actorHits>dynamic)failure="prefix-mismatch";
            }
        }
    }
    const auto* map=queryMap.get();
    const auto& b=gpu.bins;
    char line[780]{};
    std::snprintf(line,sizeof line,"audit-frame serial=%u frame=%u kind=%s shader=rayQueryEXT objects=%s reason=%s "
        "ranges=%u actorPrefix=%u objectTriangles=%u masked=%u dropped=%u "
        "hits=%u,%u,%u,%u static=%u,%u,%u,%u unmapped=%u,%u,%u,%u rangeLimit=%u",
        auditKey.serial,auditKey.frame,kind,failure?"unavailable":"primitive",failure?failure:"ok",
        map?map->count:0u,map?map->actors:0u,map?map->objects:0u,map?map->masked:0u,map?map->dropped:0u,
        hits[0],hits[1],hits[2],hits[3],b[staticBin],b[width+staticBin],b[2*width+staticBin],b[3*width+staticBin],
        b[unknownBin],b[width+unknownBin],b[2*width+unknownBin],b[3*width+unknownBin],limit);
    trace(line);
    if(failure || !map)return;
    for(Word i=0;i<map->count;++i){
        const auto& item=map->item[i];
        std::snprintf(line,sizeof line,"audit-range serial=%u frame=%u kind=%s range=%u class=%s first=%u triangles=%u "
            "asset_fnv64=%016llx atomic=%u hits=%u,%u,%u,%u bounds=%.9g,%.9g,%.9g:%.9g,%.9g,%.9g",
            auditKey.serial,auditKey.frame,kind,i,item.first<map->actors?"actor":"object",item.first,item.count,
            static_cast<unsigned long long>(item.asset),item.atomic,b[i],b[width+i],b[2*width+i],b[3*width+i],
            item.low[0],item.low[1],item.low[2],item.high[0],item.high[1],item.high[2]);
        trace(line);
    }
}
