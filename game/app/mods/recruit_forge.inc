    // Only accept an instance that the normal inventory API can reconstruct exactly.
    // Enchantments, extra strings and future opaque words stay in the stock.
    static bool asForge(const portable::EquipmentInventory& stock,
                        const portable::EquipmentInventorySaveEntry& item,CompanionForge& out){
        auto at=std::find_if(item.fields.begin(),item.fields.end(),[](const auto& f){return f.name=="EA_FORGE_POTENTIAL";});
        if(at==item.fields.end() || at->type!=1 || !std::holds_alternative<unsigned>(at->value))return false;
        out.definition=item.definition;out.potential=std::get<unsigned>(at->value);
        out.traits=CompanionTraits::copy(item.stats);
        for(unsigned i=0;i<out.core.size();++i)out.core[i]=std::bit_cast<int>(item.stats.core[i]);
        if(!out.valid())return false;
        portable::EquipmentInventory probe(stock.Catalog());
        (void)probe.Acquire(item.definition);
        auto issued=probe.CaptureSaveState();
        if(issued.instances.size()!=1 || !probe.SetStrengthenedStats(issued.instances.front().sequence,item.stats,out.potential))return false;
        return plain(item,probe.CaptureSaveState().instances.front());
    }
    static void returnForge(portable::EquipmentInventory& stock,const CompanionForge& old){
        const auto issued=stock.CaptureSaveState();
        const auto& item=issued.instances.back();
        portable::PlayerStats stats{};
        for(unsigned i=0;i<old.core.size();++i)stats.core[i]=std::bit_cast<unsigned>(old.core[i]);
        old.traits.apply(stats);
        if(item.definition!=old.definition || !stock.SetStrengthenedStats(item.sequence,stats,old.potential))
            throw std::runtime_error("cannot return strengthened item");
    }
