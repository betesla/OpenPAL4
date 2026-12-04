#pragma once
#include <cstdint>
namespace pal4 {
struct FogConfigState;
// Semantic game fields. No graphics API state identifiers or native handles.
enum class WorldFogParameter { enabled,table_mode,vertex_mode,range_based,color,start,end,density };
class IWorldFogStateSink {
public:
    virtual ~IWorldFogStateSink()=default;
    virtual bool Available()=0;
    virtual void Set(WorldFogParameter,std::uint32_t)=0;
};
class WorldFogStatePolicy final {
public:
    // Shared original gates and ordered state writes, consuming numeric CPK
    // configuration without an original memory/device interface.
    static void Apply(const FogConfigState&,IWorldFogStateSink&);
    static void Clear(const FogConfigState&,IWorldFogStateSink&);
};
}
