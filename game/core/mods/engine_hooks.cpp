#include "mods.h"
#include "engine_hooks.h"

namespace pal4::mods {
const Json& engine_functions() {
    static const Json registry=[] {
        Json table=Json::object();
        for (const auto& site:engine_sites) {
            const std::string key=site.key;
            table[key]={{"key",key},{"language","engine"},{"signature","(i32)->i32"},
                        {"unit",site.unit},{"min",site.low},{"max",site.high},
                        {"fingerprint",sha256("pal4.engine.v1:"+key)}};
        }
        return table;
    }();
    return registry;
}
} // namespace pal4::mods
