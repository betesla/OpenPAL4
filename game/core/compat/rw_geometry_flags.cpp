#include "core/compat/rw_geometry_flags.h"

namespace pal4 {

std::uint32_t RwGeometryFlags::SetAtomicFlags45(
    const std::uint32_t atomic, const std::uint32_t,
    IRwGeometryFlagsRuntime& runtime) {
    struct Services {
        IRwGeometryFlagsRuntime& runtime;
        std::uint32_t Geometry(std::uint32_t a){return runtime.ReadGeometryWord(a+24u);}
        std::uint32_t Flags(std::uint32_t g){return runtime.ReadGeometryWord(g+8u);}
        void SetFlags(std::uint32_t g,std::uint32_t value){runtime.WriteGeometryWord(g+8u,value);}
    } services{runtime};
    return PrepareAtomic(atomic,services);
}

std::uint32_t RwGeometryFlags::SetClumpFlags45(
    const std::uint32_t clump, IRwGeometryFlagsRuntime& runtime) {
    return runtime.ForAllGeometryFlagAtomics(
        clump, &SetAtomicFlags45, 0);
}

}  // namespace pal4
