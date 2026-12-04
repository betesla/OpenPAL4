#include "combat_model_pool_internal.h"
namespace pal4::portable {
CombatModelPool::CombatModelPool(std::shared_ptr<ArenaSource> source,ICombatModelLifecycle& lifecycle)
    :impl_(std::make_unique<Impl>(std::move(source),lifecycle)){}
CombatModelPool::CombatModelPool(std::shared_ptr<ArenaSource> source,ICombatModelLifecycle& lifecycle,
    CombatActorRenderBindingFactory bindings)
    :impl_(std::make_unique<Impl>(std::move(source),lifecycle,std::move(bindings))){
    if(!impl_->render_bindings)throw std::invalid_argument("Combat renderer binding factory is required");
}
CombatModelPool::~CombatModelPool(){try{Clear();}catch(...){std::terminate();}}
std::size_t CombatModelPool::CachedCount() const noexcept{return impl_->cache.size();}
void CombatModelPool::Clear(){if(impl_->busy)throw std::logic_error("Combat model pool busy");while(!impl_->cache.empty())impl_->EvictOldest();}

}
